/* bitwasm-signer's hash, bip32, bip85, address and sighash headers over libwally-core: SIGNER=wally. What is signed
 * and what is change stay core.c's decisions, and it signs with the libsecp256k1 that libwally carries */
#include <string.h>
#include <ccan/crypto/ripemd160/ripemd160.h>
#include <ccan/crypto/sha256/sha256.h>
#include <ccan/crypto/sha512/sha512.h>
#include <wally_address.h>
#include <wally_bip32.h>
#include <wally_bip85.h>
#include <wally_core.h>
#include <wally_crypto.h>
#include <wally_map.h>
#include <wally_script.h>
#include <wally_transaction.h>
#include "secp256k1_preallocated.h"

/* ccan's, before names.h takes their names */
static void c256_init(void *c) { sha256_init(c); }
static void c256_update(void *c, const void *p, size_t n) { sha256_update(c, p, n); }
static void c256_done(void *c, uint8_t out[32]) { sha256_done(c, (struct sha256 *)out); }
static void c512_init(void *c) { sha512_init(c); }
static void c512_update(void *c, const void *p, size_t n) { sha512_update(c, p, n); }
static void c512_done(void *c, uint8_t out[64]) {
    struct sha512 h;
    sha512_done(c, &h);
    memcpy(out, &h, 64);
    wally_bzero(&h, sizeof(h));
}
enum { C256 = sizeof(struct sha256_ctx), C512 = sizeof(struct sha512_ctx) };

#include "names.h"
#include "glue.h"
#include "address.h"
#include "bip32.h"
#include "bip39.h"
#include "bip85.h"
#include "hash.h"
#include "sha512.h"
#include "sighash.h"
#include "wipe.h"

_Static_assert(C256 <= sizeof(sha256_ctx) && C512 <= sizeof(sha512_ctx), "ccan's contexts fit the signer's");

/* libwally's heap, first fit: blocks one after the other, each headed by its size, odd while in use. Every function here
 * frees all it allocates, so the small one does for keys and digests; psbt.c brings its own */
static uint8_t small[1024] __attribute__((aligned(8)));
static uint8_t *heap = small;
static size_t heap_size = sizeof(small);
size_t signer_wally_peak; /* the furthest any heap was filled, for pico/tests */
enum { HEAD = 8 };

static void begin(const secp256k1_context *ctx);
static uint32_t *head(size_t at) { return (uint32_t *)(void *)(heap + at); }

void signer_wally_heap(void *mem, size_t size) {
    begin(NULL);
    heap = mem ? mem : small;
    heap_size = (mem ? size : sizeof(small)) & ~(size_t)7;
    *head(0) = (uint32_t)heap_size;
}

static void *arena_alloc(size_t n) {
    if (n > heap_size) return NULL;
    n = ((n + 7) & ~(size_t)7) + HEAD;
    if (!*head(0)) signer_wally_heap(NULL, 0);
    for (size_t at = 0; at < heap_size; at += *head(at) & ~1u) {
        if (*head(at) & 1) continue;
        while (at + *head(at) < heap_size && !(*head(at + *head(at)) & 1)) *head(at) += *head(at + *head(at));
        if (*head(at) < n) continue;
        if (*head(at) > n) *head(at + n) = *head(at) - (uint32_t)n;
        *head(at) = (uint32_t)n | 1;
        if (at + n > signer_wally_peak) signer_wally_peak = at + n;
        return heap + at + HEAD;
    }
    return NULL;
}

static void arena_free(void *p) {
    uint32_t *h = p ? (uint32_t *)(void *)((uint8_t *)p - HEAD) : NULL;
    if (!h) return;
    *h &= ~1u;
    wipe(p, *h - HEAD);
}

/* core.c's context once it passes one, as it randomizes that against side channels; until then our own */
static secp256k1_context *current;
static secp256k1_context *context(void) {
    static uint8_t mem[256] __attribute__((aligned(16)));
    if (!current && secp256k1_context_preallocated_size(SECP256K1_CONTEXT_NONE) <= sizeof(mem))
        current = secp256k1_context_preallocated_create(mem, SECP256K1_CONTEXT_NONE);
    return current;
}

static void begin(const secp256k1_context *ctx) {
    static int up;
    if (ctx) current = (secp256k1_context *)ctx;
    if (!up) {
        struct wally_operations ops = {.struct_size = sizeof(ops), .malloc_fn = arena_alloc, .free_fn = arena_free,
                                       .secp_context_fn = context};
        up = wally_set_operations(&ops) == WALLY_OK;
        if (!up) __builtin_trap();
    }
}

/* ---- hashes ---- */

void sha256_init(sha256_ctx *c) { c256_init(c); }
void sha256_update(sha256_ctx *c, const uint8_t *p, size_t n) { c256_update(c, p, n); }
void sha256_final(sha256_ctx *c, uint8_t out[32]) {
    uint32_t h[8]; /* ccan writes words */
    c256_done(c, (uint8_t *)h);
    memcpy(out, h, 32);
}
void sha256(const uint8_t *p, size_t n, uint8_t out[32]) {
    sha256_ctx c;
    sha256_init(&c);
    sha256_update(&c, p, n);
    sha256_final(&c, out);
}
void sha256d_final(sha256_ctx *c, uint8_t out[32]) {
    sha256_final(c, out);
    sha256(out, 32, out);
}

void sha512_init(sha512_ctx *c) { c512_init(c); }
void sha512_update(sha512_ctx *c, const unsigned char *p, size_t n) { c512_update(c, p, n); }
void sha512_final(sha512_ctx *c, unsigned char out[64]) { c512_done(c, out); }

/* The two-part HMAC the signer's callers feed; libwally's own takes the message whole */
void hmac_sha512_init(hmac_sha512_ctx *h, const unsigned char *key, size_t keylen) {
    unsigned char k[128] = {0};
    if (keylen > sizeof(k)) {
        sha512_init(&h->inner);
        sha512_update(&h->inner, key, keylen);
        sha512_final(&h->inner, k);
    } else {
        memcpy(k, key, keylen);
    }
    for (size_t i = 0; i < sizeof(k); i++) k[i] ^= 0x36;
    sha512_init(&h->inner);
    sha512_update(&h->inner, k, sizeof(k));
    for (size_t i = 0; i < sizeof(k); i++) k[i] ^= 0x36 ^ 0x5c;
    sha512_init(&h->outer);
    sha512_update(&h->outer, k, sizeof(k));
    wipe(k, sizeof(k));
}
void hmac_sha512_final(hmac_sha512_ctx *h, unsigned char out[64]) {
    sha512_final(&h->inner, out);
    sha512_update(&h->outer, out, 64);
    sha512_final(&h->outer, out);
}

void pbkdf2_hmac_sha512(const unsigned char *pw, size_t pwlen, const unsigned char *salt, size_t saltlen,
                        unsigned int iter, unsigned char out[64]) {
    begin(NULL);
    if (wally_pbkdf2_hmac_sha512(pw, pwlen, salt, saltlen, 0, iter, out, 64)) __builtin_trap();
}

void ripemd160(const uint8_t *p, size_t n, uint8_t out[20]) {
    begin(NULL);
    if (wally_ripemd160(p, n, out, 20)) __builtin_trap();
}
void hash160(const uint8_t *p, size_t n, uint8_t out[20]) {
    begin(NULL);
    if (wally_hash160(p, n, out, 20)) __builtin_trap();
}

/* ---- keys ---- */

int bip32_pubkey(const secp256k1_context *ctx, const uint8_t key[32], uint8_t out[33]) {
    begin(ctx);
    return wally_ec_public_key_from_private_key(key, 32, out, 33) == WALLY_OK;
}

/* A node as libwally has it; with its public key when known, or libwally computes that */
static int to_wally(const bip32_node_t *n, const uint8_t *pub, struct ext_key *out) {
    return bip32_key_init(BIP32_VER_MAIN_PRIVATE, 0, 0, n->chain, 32, pub, pub ? 33 : 0, n->key, 32, NULL, 0, NULL, 0,
                          out) == WALLY_OK;
}

static int from_wally(int ok, struct ext_key *k, bip32_node_t *out) {
    if (ok) {
        memcpy(out->key, k->priv_key + 1, 32);
        memcpy(out->chain, k->chain_code, 32);
    } else {
        wipe(out, sizeof(*out));
    }
    wipe(k, sizeof(*k));
    return ok;
}

int bip32_master(const uint8_t seed[64], bip32_node_t *out) {
    struct ext_key k;
    begin(NULL);
    return from_wally(!bip32_key_from_seed(seed, 64, BIP32_VER_MAIN_PRIVATE, BIP32_FLAG_SKIP_HASH, &k), &k, out);
}

int bip32_derive(const secp256k1_context *ctx, const bip32_node_t *from, const uint32_t *path, unsigned int depth,
                 bip32_node_t *out) {
    struct ext_key parent, k;
    int ok;
    begin(ctx);
    if (!depth) return *out = *from, 1;
    ok = to_wally(from, NULL, &parent) &&
         !bip32_key_from_parent_path(&parent, path, depth, BIP32_FLAG_KEY_PRIVATE | BIP32_FLAG_SKIP_HASH, &k);
    wipe(&parent, sizeof(parent));
    return from_wally(ok, &k, out);
}

int bip32_child(const bip32_node_t *parent, const uint8_t parent_pub[33], uint32_t i, bip32_node_t *out) {
    struct ext_key p, k;
    int ok;
    begin(NULL);
    ok = !(i & BIP32_INITIAL_HARDENED_CHILD) && to_wally(parent, parent_pub, &p) &&
         !bip32_key_from_parent(&p, i, BIP32_FLAG_KEY_PRIVATE | BIP32_FLAG_SKIP_HASH, &k);
    wipe(&p, sizeof(p));
    return from_wally(ok, &k, out);
}

int bip32_pub_child(const uint8_t pub[33], const uint8_t chain[32], uint32_t i, uint8_t out[33],
                    uint8_t out_chain[32]) {
    struct ext_key p, k;
    begin(NULL);
    if (i & BIP32_INITIAL_HARDENED_CHILD ||
        bip32_key_init(BIP32_VER_MAIN_PUBLIC, 0, 0, chain, 32, pub, 33, NULL, 0, NULL, 0, NULL, 0, &p) ||
        bip32_key_from_parent(&p, i, BIP32_FLAG_KEY_PUBLIC | BIP32_FLAG_SKIP_HASH, &k))
        return 0;
    memcpy(out, k.pub_key, 33);
    memcpy(out_chain, k.chain_code, 32);
    return 1;
}

int bip85_bip39(const secp256k1_context *ctx, const bip32_node_t *root, unsigned int words, uint32_t index, char *out,
                size_t cap) {
    struct ext_key k;
    uint8_t ent[64];
    size_t len = 0;
    int n = 0;
    begin(ctx);
    if ((words == 12 || words == 18 || words == 24) && index < BIP32_INITIAL_HARDENED_CHILD &&
        to_wally(root, NULL, &k) && !bip85_get_bip39_entropy(&k, NULL, words, index, ent, sizeof(ent), &len))
        n = bip39_mnemonic_from_entropy(ent, len, out, cap);
    wipe(&k, sizeof(k));
    wipe(ent, sizeof(ent));
    return n;
}

/* ---- addresses ---- */

static int take(int rc, char *s, char *out, size_t cap) {
    int ok = !rc && strlen(s) < cap;
    if (ok) strcpy(out, s);
    else out[0] = 0;
    if (!rc) wally_free_string(s);
    return ok;
}

void base58check_data(const uint8_t *p, size_t n, char *out) {
    char *s = NULL;
    begin(NULL);
    take(n > BASE58CHECK_MAX_IN || wally_base58_from_bytes(p, n, BASE58_FLAG_CHECKSUM, &s), s, out, BASE58CHECK_MAX_OUT);
}

int base58check_decode(const char *s, size_t len, uint8_t *out, size_t n) {
    uint8_t buf[BASE58CHECK_MAX_IN + 4];
    size_t written = 0;
    begin(NULL);
    if (n > BASE58CHECK_MAX_IN || !len || len > BASE58CHECK_MAX_OUT ||
        wally_base58_n_to_bytes(s, len, BASE58_FLAG_CHECKSUM, buf, sizeof(buf), &written) || written != n)
        return 0;
    memcpy(out, buf, n);
    return 1;
}

int address_encode(const uint8_t *spk, size_t len, int testnet, char out[ADDRESS_MAX]) {
    char *s = NULL;
    int rc;
    begin(NULL);
    if (len >= 4 && len <= 42 && (!spk[0] || (spk[0] >= 0x51 && spk[0] <= 0x60)) && spk[1] == len - 2)
        rc = wally_addr_segwit_from_bytes(spk, len, testnet ? "tb" : "bc", 0, &s);
    else
        rc = wally_scriptpubkey_to_address(
            spk, len, testnet ? WALLY_NETWORK_BITCOIN_TESTNET : WALLY_NETWORK_BITCOIN_MAINNET, &s);
    return take(rc, s, out, ADDRESS_MAX);
}

/* ---- digests ---- */

/* The plan as libwally's transaction, pointing at its scripts instead of copying them: the heap has no room to spare */
const struct wally_tx *signer_wally_tx(const plan_t *p) {
    static struct wally_tx_input in[PLAN_MAX_INPUTS];
    static struct wally_tx_output out[PLAN_MAX_OUTPUTS];
    static struct wally_tx tx;
    if (p->n_inputs > PLAN_MAX_INPUTS || p->n_outputs > PLAN_MAX_OUTPUTS) return NULL;
    memset(in, 0, sizeof(in));
    memset(out, 0, sizeof(out));
    for (unsigned int i = 0; i < p->n_inputs; i++) {
        memcpy(in[i].txhash, p->inputs[i].prev_txid, 32);
        in[i].index = p->inputs[i].prev_vout;
        in[i].sequence = p->inputs[i].sequence;
    }
    for (unsigned int i = 0; i < p->n_outputs; i++) {
        const plan_script_t *s = &p->outputs[i].spk;
        if (s->len > PLAN_MAX_SPK) return NULL;
        out[i].satoshi = p->outputs[i].amount;
        out[i].script = s->len ? (unsigned char *)s->bytes : NULL;
        out[i].script_len = s->len;
    }
    tx = (struct wally_tx){.version = (uint32_t)p->tx_version, .locktime = p->locktime,
                           .inputs = in, .num_inputs = p->n_inputs, .inputs_allocation_len = p->n_inputs,
                           .outputs = out, .num_outputs = p->n_outputs, .outputs_allocation_len = p->n_outputs};
    return &tx;
}

static int digest_all(const plan_t *p, unsigned int index, const uint8_t *code, size_t code_len, uint32_t flags,
                      uint8_t out[32]) {
    const struct wally_tx *tx = signer_wally_tx(p);
    return tx && !wally_tx_get_btc_signature_hash(tx, index, code, code_len, p->inputs[index].amount,
                                                  WALLY_SIGHASH_ALL, flags, out, 32);
}

/* Whether spk is program, or P2SH of it */
static int pays_to(const plan_script_t *spk, const uint8_t *program, size_t n) {
    uint8_t h[20];
    hash160(program, n, h);
    return (spk->len == n && !memcmp(spk->bytes, program, n)) ||
           (spk->len == 23 && spk->bytes[0] == 0xa9 && spk->bytes[1] == 20 && spk->bytes[22] == 0x87 &&
            !memcmp(spk->bytes + 2, h, 20));
}

int sighash_bip143_p2wpkh(const plan_t *p, unsigned int index, const uint8_t pkh[20], uint8_t out[32]) {
    uint8_t program[22] = {0x00, 20}, code[25] = {0x76, 0xa9, 0x14};
    if (index >= p->n_inputs) return 0;
    begin(NULL);
    memcpy(program + 2, pkh, 20);
    memcpy(code + 3, pkh, 20);
    code[23] = 0x88, code[24] = 0xac;
    return pays_to(&p->inputs[index].spk, program, sizeof(program)) &&
           digest_all(p, index, code, sizeof(code), WALLY_TX_FLAG_USE_WITNESS, out);
}

int sighash_bip143_p2wsh(const plan_t *p, unsigned int index, const plan_wscript_t *ws, uint8_t out[32]) {
    uint8_t program[34] = {0x00, 32};
    if (index >= p->n_inputs || ws->len > PLAN_MAX_WSCRIPT) return 0;
    begin(NULL);
    sha256(ws->bytes, ws->len, program + 2);
    return pays_to(&p->inputs[index].spk, program, sizeof(program)) &&
           digest_all(p, index, ws->bytes, ws->len, WALLY_TX_FLAG_USE_WITNESS, out);
}

int sighash_legacy(const plan_t *p, unsigned int index, const uint8_t *code, size_t code_len, uint8_t out[32]) {
    if (index >= p->n_inputs || code_len > PLAN_MAX_WSCRIPT) return 0;
    begin(NULL);
    return digest_all(p, index, code, code_len, 0, out);
}

int sighash_bip341_keypath(const secp256k1_context *ctx, const plan_t *p, unsigned int index, uint8_t hash_type,
                           uint8_t out[32]) {
    uint64_t values[PLAN_MAX_INPUTS];
    struct wally_map_item items[PLAN_MAX_INPUTS] = {0};
    struct wally_map scripts = {.items = items, .num_items = p->n_inputs, .items_allocation_len = p->n_inputs};
    const struct wally_tx *tx;

    if (index >= p->n_inputs || (hash_type > 3 && (hash_type < 0x81 || hash_type > 0x83))) return 0;
    if ((hash_type & 3) == 3 && index >= p->n_outputs) return 0;
    begin(ctx);
    tx = signer_wally_tx(p);
    if (!tx) return 0;
    for (unsigned int i = 0; i < p->n_inputs; i++) {
        values[i] = p->inputs[i].amount;
        items[i].key_len = i; /* an integer key, as wally_map_add_integer has it */
        items[i].value = (unsigned char *)p->inputs[i].spk.bytes;
        items[i].value_len = p->inputs[i].spk.len;
    }
    return !wally_tx_get_btc_taproot_signature_hash(tx, index, &scripts, values, p->n_inputs, NULL, 0, 0,
                                                    WALLY_NO_CODESEPARATOR, NULL, 0, hash_type, 0, out, 32);
}
