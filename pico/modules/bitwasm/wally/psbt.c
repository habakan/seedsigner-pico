/* parser.wasm's exports over libwally-core, natively: PSBT to plan_t (plan.h), and the signer's signatures
 * back into a PSBT. libwally does the parsing and the writing; what counts as ours to sign follows parser/c/src/psbt.c */
#include <string.h>
#include <wally_core.h>
#include <wally_map.h>
#include <wally_psbt.h>
#include <wally_transaction.h>
#include "glue.h"
#include "psbt_parser.h"
#include "tx.h"
#include "wipe.h"

/* The camera borrows this while it scans, so nothing here outlives a scan. The heap is what is left of it: a PSBT
 * libwally needs more for is refused */
#ifndef WALLY_POOL_KB
#define WALLY_POOL_KB 110
#endif
static union {
    struct {
        uint8_t in[PSBT_MAX]; /* the PSBT, then the signed one in its place */
        plan_t plan;
        plan_sig_t sigs[PLAN_MAX_SIGS];
        uint8_t nonces[PLAN_MAX_INPUTS][33], points[PLAN_MAX_SIGS][33];
        uint32_t prevtx_off[PLAN_MAX_INPUTS], prevtx_len[PLAN_MAX_INPUTS];
        uint8_t heap[] __attribute__((aligned(8)));
    };
    uint8_t bytes[WALLY_POOL_KB * 1024];
} pool __attribute__((aligned(8)));
#define HEAP_SIZE (sizeof(pool.bytes) - (size_t)(pool.heap - pool.bytes))

static int parsed, lent;
static const uint8_t exfil_key[9] = {0xfc, 7, 'b', 'i', 't', 'w', 'a', 's', 'm'};

typedef struct {
    int found;
    uint8_t depth;
    uint32_t path[PLAN_MAX_DEPTH];
    const uint8_t *pubkey;
} cand_t;

static uint32_t le32(const uint8_t *b) {
    return b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
}

/* The first entry with our fingerprint and a depth that fits */
static void keypath(const struct wally_map_item *e, uint32_t fp, cand_t *c) {
    const uint8_t *v = e->value;
    size_t depth = (e->value_len - 4) / 4;
    if (e->value_len < 4 || c->found || depth > PLAN_MAX_DEPTH ||
        ((uint32_t)v[0] << 24 | (uint32_t)v[1] << 16 | (uint32_t)v[2] << 8 | v[3]) != fp)
        return;
    c->found = 1;
    c->depth = (uint8_t)depth;
    c->pubkey = e->key;
    for (size_t i = 0; i < depth; i++) c->path[i] = le32(v + 4 + 4 * i);
}

static void bip32_cand(const struct wally_map *m, uint32_t fp, cand_t *c) {
    for (size_t i = 0; i < m->num_items; i++)
        if (m->items[i].key_len == 33) keypath(&m->items[i], fp, c);
}

/* Key-path entries only: libwally keeps the leaf hashes of each key in a parallel map */
static void tap_cand(const struct wally_map *paths, const struct wally_map *hashes, uint32_t fp, cand_t *c) {
    for (size_t i = 0; i < paths->num_items; i++) {
        size_t at;
        if (wally_map_find(hashes, paths->items[i].key, 32, &at) || !at || hashes->items[at - 1].value_len) continue;
        keypath(&paths->items[i], fp, c);
    }
}

static int set_script(plan_script_t *s, const uint8_t *b, size_t n) {
    if (n > PLAN_MAX_SPK) return 0;
    memset(s, 0, sizeof(*s));
    s->len = (uint8_t)n;
    if (n) memcpy(s->bytes, b, n);
    return 1;
}

static int is_p2sh(const plan_script_t *s) {
    return s->len == 23 && s->bytes[0] == 0xa9 && s->bytes[1] == 20 && s->bytes[22] == 0x87;
}
static int is_p2wpkh(const plan_script_t *s) {
    return s->len == 22 && s->bytes[0] == 0 && s->bytes[1] == 20;
}
static int is_p2tr(const plan_script_t *s) {
    return s->len == 34 && s->bytes[0] == 0x51 && s->bytes[1] == 32;
}
static int is_p2pkh(const plan_script_t *s) {
    return s->len == 25 && s->bytes[0] == 0x76 && s->bytes[1] == 0xa9 && s->bytes[2] == 20 && s->bytes[23] == 0x88 &&
           s->bytes[24] == 0xac;
}
static int is_p2wsh(const plan_script_t *s) {
    return s->len == 34 && s->bytes[0] == 0 && s->bytes[1] == 32;
}

/* An anti-exfil entry of this subtype: the host's nonce (1), or our Q for a key (2) */
static int is_exfil(const struct wally_map_item *e, uint8_t subtype, size_t rest) {
    return e->key && e->key_len == sizeof(exfil_key) + 1 + rest && !memcmp(e->key, exfil_key, sizeof(exfil_key)) &&
           e->key[sizeof(exfil_key)] == subtype;
}

/* A compact size at *at, which moves past it; more than PSBT_MAX when it is cut off */
static size_t compact(size_t *at, size_t len) {
    size_t n, v = 0;
    if (*at >= len) return PSBT_MAX + 1;
    v = pool.in[(*at)++];
    if (v < 0xfd) return v;
    n = (size_t)1 << (v - 0xfc);
    if (n > 4 || len - *at < n) return PSBT_MAX + 1;
    v = 0;
    for (size_t i = 0; i < n; i++) v |= (size_t)pool.in[*at + i] << (8 * i);
    *at += n;
    return v;
}

/* Where each input's NON_WITNESS_UTXO is, which libwally does not say. The signer hashes those bytes against the
 * txid again, so a wrong answer here could only make it refuse */
static int find_prevtxs(size_t len) {
    size_t at = 5;
    for (int map = -1; map < pool.plan.n_inputs; map++) {
        for (;;) {
            size_t klen = compact(&at, len), key = at, vlen;
            if (!klen) break;
            if (klen > len - at) return 0;
            at += klen;
            vlen = compact(&at, len);
            if (vlen > len - at) return 0;
            if (map >= 0 && klen == 1 && pool.in[key] == 0) {
                pool.prevtx_off[map] = (uint32_t)at;
                pool.prevtx_len[map] = (uint32_t)vlen;
            }
            at += vlen;
        }
    }
    return 1;
}

static int fill_input(const struct wally_psbt_input *pi, unsigned int idx, uint32_t fp) {
    plan_input_t *in = &pool.plan.inputs[idx];
    const struct wally_map_item *rs = wally_map_get_integer(&pi->psbt_fields, 0x04);
    const struct wally_map_item *ws = wally_map_get_integer(&pi->psbt_fields, 0x05);
    const cand_t *c = NULL;
    cand_t bip32 = {0}, tap = {0};
    const int finalized = pi->final_witness || wally_map_get_integer(&pi->psbt_fields, 0x07);
    const int wpkh_redeem = rs && rs->value_len == 22 && rs->value[0] == 0 && rs->value[1] == 20;
    const int wsh_redeem = rs && rs->value_len == 34 && rs->value[0] == 0 && rs->value[1] == 32;
    int signed_by_cand, script;
    size_t at = 0;

    bip32_cand(&pi->keypaths, fp, &bip32);
    tap_cand(&pi->taproot_leaf_paths, &pi->taproot_leaf_hashes, fp, &tap);
    signed_by_cand = bip32.found && !wally_map_find(&pi->signatures, bip32.pubkey, 33, &at) && at;
    for (size_t i = 0; i < pi->unknowns.num_items; i++) {
        const struct wally_map_item *e = &pi->unknowns.items[i];
        if (!is_exfil(e, 1, 0)) continue;
        if (e->value_len != 32) return P_ERR_FORMAT;
        pool.nonces[idx][0] = 1;
        memcpy(pool.nonces[idx] + 1, e->value, 32);
    }

    if (pi->utxo) {
        /* wally_tx_get_txid() would write the transaction out again, which the heap has no room for past 20 KB */
        const struct wally_tx_output *o;
        tx_info_t info;
        if (in->prev_vout >= pi->utxo->num_outputs ||
            !tx_parse(pool.in + pool.prevtx_off[idx], pool.prevtx_len[idx], NULL, &info) ||
            memcmp(info.txid, in->prev_txid, 32))
            return P_ERR_UTXO_MISMATCH;
        o = &pi->utxo->outputs[in->prev_vout];
        in->amount = o->satoshi;
        if (!set_script(&in->spk, o->script, o->script_len)) return P_ERR_UNSUPPORTED;
    }
    if (pi->witness_utxo) {
        const struct wally_tx_output *o = pi->witness_utxo;
        plan_script_t spk;
        if (!set_script(&spk, o->script, o->script_len)) return P_ERR_UNSUPPORTED;
        if (pi->utxo && (in->amount != o->satoshi || memcmp(&in->spk, &spk, sizeof(spk)))) return P_ERR_UTXO_MISMATCH;
        in->amount = o->satoshi;
        in->spk = spk;
    }
    if (!pi->utxo && !pi->witness_utxo) return P_ERR_UTXO;
    if (pi->sighash > 0xff) return P_ERR_UNSUPPORTED;

    /* P2WSH, bare or in P2SH, by its witness script; or a P2SH whose redeem script is the multisig itself */
    script = is_p2wsh(&in->spk) || (is_p2sh(&in->spk) && wsh_redeem);
    if (!script && is_p2sh(&in->spk) && rs && !wpkh_redeem) ws = rs, script = 1;
    if (is_p2tr(&in->spk)) {
        if (tap.found && !wally_map_get_integer(&pi->psbt_fields, 0x13) && !wally_map_get_integer(&pi->psbt_fields, 0x18))
            c = &tap;
    } else if (bip32.found && !signed_by_cand &&
               (is_p2wpkh(&in->spk) || (is_p2sh(&in->spk) && wpkh_redeem) || is_p2pkh(&in->spk) ||
                (script && ws && ws->value_len <= PLAN_MAX_WSCRIPT))) {
        c = &bip32;
    }
    if (!c || finalized) return P_OK;
    /* Our Q without our signature: finalizing would write the same key again */
    for (size_t i = 0; i < pi->unknowns.num_items; i++) {
        const struct wally_map_item *e = &pi->unknowns.items[i];
        if (c == &tap ? is_exfil(e, 2, 32) && !memcmp(e->key + sizeof(exfil_key) + 1, in->spk.bytes + 2, 32)
                      : is_exfil(e, 2, 33) && !memcmp(e->key + sizeof(exfil_key) + 1, bip32.pubkey, 33))
            return P_ERR_DUPLICATE;
    }
    /* libwally reads an explicit SIGHASH_DEFAULT as none given, which for ECDSA is then ALL */
    in->sighash_type = pi->sighash ? (uint8_t)pi->sighash : c == &tap ? 0x00 : 0x01;
    in->key.depth = c->depth;
    in->key.fingerprint = fp;
    memcpy(in->key.path, c->path, sizeof(c->path));
    if (ws && script) {
        pool.plan.wscripts[idx].len = (uint16_t)ws->value_len;
        memcpy(pool.plan.wscripts[idx].bytes, ws->value, ws->value_len);
    }
    return P_OK;
}

static void fill_output(const struct wally_psbt_output *po, unsigned int idx, uint32_t fp) {
    plan_output_t *o = &pool.plan.outputs[idx];
    const cand_t *c = NULL;
    cand_t bip32 = {0}, tap = {0};
    bip32_cand(&po->keypaths, fp, &bip32);
    tap_cand(&po->taproot_leaf_paths, &po->taproot_leaf_hashes, fp, &tap);
    if (is_p2tr(&o->spk)) {
        if (tap.found && !po->taproot_tree.num_items) c = &tap;
    } else if (bip32.found && (is_p2wpkh(&o->spk) || is_p2sh(&o->spk) || is_p2wsh(&o->spk) || is_p2pkh(&o->spk))) {
        c = &bip32;
    }
    if (!c) return;
    o->key.depth = c->depth;
    o->key.fingerprint = fp;
    memcpy(o->key.path, c->path, sizeof(c->path));
}

static int fill(const struct wally_psbt *p, size_t len, uint32_t fp) {
    const struct wally_tx *tx = p->tx;
    plan_t *plan = &pool.plan;
    int rc;
    if (p->version != 0) return P_ERR_UNSUPPORTED;
    if (!tx || !tx->num_inputs || !tx->num_outputs) return P_ERR_TX;
    if (tx->num_inputs > PLAN_MAX_INPUTS || tx->num_outputs > PLAN_MAX_OUTPUTS) return P_ERR_LIMIT;
    if (p->num_inputs != tx->num_inputs || p->num_outputs != tx->num_outputs) return P_ERR_FORMAT;
    plan->tx_version = (int32_t)tx->version;
    plan->locktime = tx->locktime;
    plan->n_inputs = (uint8_t)tx->num_inputs;
    plan->n_outputs = (uint8_t)tx->num_outputs;
    for (size_t i = 0; i < tx->num_inputs; i++) {
        if (tx->inputs[i].script_len) return P_ERR_TX;
        memcpy(plan->inputs[i].prev_txid, tx->inputs[i].txhash, 32);
        plan->inputs[i].prev_vout = tx->inputs[i].index;
        plan->inputs[i].sequence = tx->inputs[i].sequence;
    }
    for (size_t i = 0; i < tx->num_outputs; i++) {
        plan->outputs[i].amount = tx->outputs[i].satoshi;
        if (!set_script(&plan->outputs[i].spk, tx->outputs[i].script, tx->outputs[i].script_len))
            return P_ERR_UNSUPPORTED;
    }
    if (!find_prevtxs(len)) return P_ERR_FORMAT;
    for (size_t i = 0; i < tx->num_inputs; i++)
        if ((rc = fill_input(&p->inputs[i], (unsigned int)i, fp))) return rc;
    for (size_t i = 0; i < tx->num_outputs; i++) fill_output(&p->outputs[i], (unsigned int)i, fp);
    return P_OK;
}

unsigned char *parser_input(void) { return pool.in; }
unsigned int parser_input_cap(void) { return PSBT_MAX; }
plan_t *parser_plan(void) { return &pool.plan; }
plan_sig_t *parser_sigs(void) { return pool.sigs; }
unsigned char *parser_nonces(void) { return pool.nonces[0]; }
unsigned char *parser_nonce_points(void) { return pool.points[0]; }
unsigned char *parser_output(void) { return pool.in; }
unsigned int parser_prevtx_off(unsigned int i) { return i < PLAN_MAX_INPUTS ? pool.prevtx_off[i] : 0; }
unsigned int parser_prevtx_len(unsigned int i) { return i < PLAN_MAX_INPUTS ? pool.prevtx_len[i] : 0; }

/* libwally reports every malformed PSBT, and one its heap is too small for, as one of two errors */
int parser_parse(unsigned int len, unsigned int fp) {
    struct wally_psbt *p = NULL;
    int rc;
    if (lent) return P_ERR_LIMIT;
    parsed = 0;
    memset(&pool.plan, 0, (size_t)(pool.heap - (uint8_t *)&pool.plan));
    if (len > PSBT_MAX) return P_ERR_LIMIT;
    if (len < 5 || memcmp(pool.in, "psbt\xff", 5)) return P_ERR_MAGIC;
    signer_wally_heap(pool.heap, HEAP_SIZE);
    /* COMPLETE: refuse bytes after the last map */
    rc = wally_psbt_from_bytes(pool.in, len, WALLY_PSBT_PARSE_FLAG_COMPLETE, &p);
    rc = rc == WALLY_ENOMEM ? P_ERR_LIMIT : rc ? P_ERR_FORMAT : fill(p, len, fp);
    wally_psbt_free(p);
    signer_wally_heap(NULL, 0);
    if (rc) {
        memset(&pool.plan, 0, sizeof(pool.plan));
        return rc;
    }
    pool.plan.magic = PLAN_MAGIC;
    pool.plan.version = PLAN_VERSION;
    parsed = 1;
    return P_OK;
}

static int add_sig(struct wally_psbt *p, unsigned int k) {
    const plan_sig_t *s = &pool.sigs[k];
    const uint8_t *q = pool.points[k];
    struct wally_psbt_input *in;
    uint8_t key[sizeof(exfil_key) + 1 + 33];
    int p2tr;
    if (s->input >= pool.plan.n_inputs || !pool.plan.inputs[s->input].key.depth || s->sig_len > sizeof(s->sig)) return 0;
    in = &p->inputs[s->input];
    p2tr = is_p2tr(&pool.plan.inputs[s->input].spk);
    if (p2tr ? s->pubkey[0] || wally_psbt_input_set_taproot_signature(in, s->sig, s->sig_len)
             : wally_psbt_input_add_signature(in, s->pubkey, 33, s->sig, s->sig_len))
        return 0;
    if (!memcmp(q, (const uint8_t[33]){0}, 33)) return 1;
    if (q[0] != 2 && q[0] != 3) return 0;
    memcpy(key, exfil_key, sizeof(exfil_key));
    key[sizeof(exfil_key)] = 2;
    memcpy(key + sizeof(exfil_key) + 1, s->pubkey + p2tr, 33u - (unsigned)p2tr);
    return !wally_map_add(&in->unknowns, key, sizeof(key) - (size_t)p2tr, q, 33);
}

/* The unsigned transaction, each input's signatures and anti-exfil Qs, and nothing else, as SeedSigner trims. It takes
 * the PSBT's place, so another needs parser_parse() first. Its length, or -P_ERR_SIG */
int parser_finalize_trimmed(unsigned int n) {
    struct wally_psbt *p = NULL;
    size_t written = 0;
    int ok;
    if (lent || !parsed || n > PLAN_MAX_SIGS) return -P_ERR_SIG;
    parsed = 0;
    signer_wally_heap(pool.heap, HEAP_SIZE);
    ok = !wally_psbt_from_tx(signer_wally_tx(&pool.plan), 0, 0, &p);
    for (unsigned int k = 0; ok && k < n; k++) ok = add_sig(p, k);
    ok = ok && !wally_psbt_to_bytes(p, 0, pool.in, sizeof(pool.in), &written) && written <= sizeof(pool.in);
    wally_psbt_free(p);
    signer_wally_heap(NULL, 0);
    return ok ? (int)written : -P_ERR_SIG;
}

/* The pool, for modwally.c's memory() and the camera: the names are modwamr.c's, whose pool it borrows otherwise.
 * The borrower wipes what it wrote before returning it */
void *wally_pool(size_t *size) {
    *size = sizeof(pool.bytes);
    return pool.bytes;
}
int wally_pool_lent(void) { return lent; }

uint8_t *wamr_pool_borrow(size_t *size) {
    if (lent) return NULL;
    wipe(&pool, sizeof(pool));
    parsed = 0, lent = 1, *size = sizeof(pool.bytes);
    return pool.bytes;
}
void wamr_pool_return(void) { lent = 0; }
