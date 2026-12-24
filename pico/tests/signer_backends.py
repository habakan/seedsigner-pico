"""Both signers (pico/Makefile's SIGNER) as host libraries, against each other: make -C pico check-signers.

    signer_backends.py own.so wally.so <directory of .psbt files>
"""
import ctypes
import glob
import os
import random
import struct
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../..")
sys.path.insert(0, os.path.join(ROOT, "src"))
from bitwasm_signer import wamr
from bitwasm_signer.signer import PLAN_N_INPUTS, PLAN_SIZE, Signer, SignerError

BIP39 = "abandon " * 11 + "about"
R = random.Random(1)
own, wally = (ctypes.CDLL(os.path.abspath(p)) for p in sys.argv[1:3])


class Native:
    """bitwasm_signer.wamr.Instance over a library, its memory being the process's own"""

    class Memory:
        def __len__(self):
            return (1 << 63) - 1

        def __getitem__(self, k):
            if isinstance(k, slice):
                return bytearray(ctypes.string_at(k.start, k.stop - k.start))
            return ctypes.string_at(k, 1)[0]

        def __setitem__(self, k, v):
            ctypes.memmove(k.start, bytes(v), k.stop - k.start)

    POINTERS = "input plan prevtx nonces nonce_points sigs message_sig wordlist".split()

    def __init__(self, lib):
        self.lib, self.memory = lib, self.Memory()

    def __getattr__(self, name):
        f = self.lib[name]
        if name.endswith("_output") or name[7:] in self.POINTERS:
            f.restype = ctypes.c_void_p
        return f


class NativeSigner(Signer):
    def __init__(self, lib):
        self._e = Native(lib)
        self._m = self._e.memory
        self._reviewed = False

    # struct.unpack_from needs a buffer, so these copy the fixed-size outputs out first
    def _at(self, name, size):
        return ctypes.string_at(getattr(self._e, name)(), size)

    def review(self):
        rc = self._e.signer_review()
        if rc:
            raise SignerError("review", rc)
        self._reviewed = True
        return self._at("signer_review_output", 64)

    def display(self):
        rc = self._e.signer_display()
        if rc:
            raise SignerError("display", rc)
        return self._at("signer_display_output", 2968)


def attempt(f, *a, **k):
    try:
        return f(*a, **k)
    except (SignerError, RuntimeError, ValueError) as e:
        return str(e)


count = 0


def same(what, a, b):
    global count
    count += 1
    assert a == b, f"{what}\n own   {a}\n wally {b}"


def both(what, f):
    """f(library) returns a comparable value"""
    a = f(own)
    same(what, a, f(wally))
    return a


def out(lib, name, size, *args):
    buf = ctypes.create_string_buffer(b"\xaa" * size, size)
    lib[name].restype = ctypes.c_int
    ok = lib[name](*args, buf)
    return ok, buf.raw if ok else None


def scripts():
    b = R.randbytes
    return R.choice([b"\x00\x14" + b(20), b"\x00\x20" + b(32), b"\x51\x20" + b(32), b"\xa9\x14" + b(20) + b"\x87",
                     b"\x76\xa9\x14" + b(20) + b"\x88\xac", b"\x6a\x51" + b(81), b"", b(R.randrange(84))])


def random_plan(n_in, n_out, spk0=None):
    p = bytearray(PLAN_SIZE)
    struct.pack_into("<IIiIBB", p, 0, 0x4E4C5042, 4, R.choice([1, 2, -1, R.getrandbits(31)]), R.getrandbits(32), n_in, n_out)
    for i in range(n_in):
        at, spk = 24 + 176 * i, spk0 or scripts() or b"\x51"  # libwally refuses to sum up an empty one
        p[at:at + 32] = R.randbytes(32)
        struct.pack_into("<IIQB", p, at + 32, R.choice([0, 1, R.getrandbits(32)]), R.getrandbits(32),
                         R.randrange(21 * 10**14), len(spk))
        p[at + 49:at + 49 + len(spk)] = spk
    for i in range(n_out):
        at, spk = 24 + 176 * 16 + 136 * i, scripts()
        struct.pack_into("<QB", p, at, R.randrange(21 * 10**14), len(spk))
        p[at + 9:at + 9 + len(spk)] = spk
    return bytes(p)


def primitives():
    import hashlib

    def h160(b):
        return both("hash160", lambda l: out(l, "hash160" if l is own else "signer_hash160", 20, b, len(b)) and
                    hashed(l, b))

    def hashed(l, b):
        buf = ctypes.create_string_buffer(20)
        l["hash160" if l is own else "signer_hash160"](b, len(b), buf)
        return buf.raw

    for n in range(300):
        spk = scripts()
        for net in 0, 1:
            both(f"address {spk.hex()}", lambda l: out(l, "address_encode", 75, spk, len(spk), net)[0] and
                 out(l, "address_encode", 75, spk, len(spk), net)[1].split(b"\0")[0])
    for ver in range(17):  # witness programs of every length
        for n in range(2, 41):
            spk = bytes([ver and 0x50 + ver, n]) + R.randbytes(n)
            both(f"address {spk.hex()}", lambda l: out(l, "address_encode", 75, spk, len(spk), 0)[0] and
                 out(l, "address_encode", 75, spk, len(spk), 0)[1].split(b"\0")[0])
    for n in range(1, 79):
        raw = bytes(R.randrange(3)) + R.randbytes(78)
        raw = raw[:n]

        def enc(l):
            buf = ctypes.create_string_buffer(120)
            l.base58check_data(raw, n, buf)
            return buf.value
        text = both("base58", enc)
        for t in text, b"1" + text, text[:-1] + (b"2" if text[-1:] != b"2" else b"3"), text[1:], text + b" ", b"0" + text:
            for m in n, n + 1:
                if m <= 78:
                    def dec(l):
                        buf = ctypes.create_string_buffer(m)
                        return (l.base58check_decode(t, len(t), buf, m), buf.raw)
                    a, b = dec(own), dec(wally)
                    same(f"base58 decode {t}", a if a[0] else 0, b if b[0] else 0)

    for l in own, wally:
        l.sighash_bip341_keypath.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_uint, ctypes.c_uint8, ctypes.c_char_p]
        l.secp256k1_context_create.restype = ctypes.c_void_p
    ctx = {id(l): l.secp256k1_context_create(1) for l in (own, wally)}
    for t in range(400):
        full = t < 20
        n_in, n_out = (16, 16) if full else (R.randrange(1, 17), R.randrange(1, 17))
        p, i = random_plan(n_in, n_out), R.randrange(n_in + 1)
        if i < n_in:  # core.c asks for a P2TR input alone, and libwally refuses another
            at = 24 + 176 * i + 48
            p = p[:at] + b"\x22\x51\x20" + R.randbytes(32) + p[at + 35:]
        for ht in (0, 1, 2, 3, 4, 0x80, 0x81, 0x82, 0x83, 0x84, 0xFF):
            both(f"bip341 {ht:#x}", lambda l: out(l, "sighash_bip341_keypath", 32, ctypes.c_void_p(ctx[id(l)]), p, i,
                                                 ctypes.c_uint8(ht)))
        code = R.randbytes(R.choice([1, 25, 252, 253, 520, 521]))
        both("legacy", lambda l: out(l, "sighash_legacy", 32, p, i, code, len(code)))
        pkh = R.randbytes(20)
        prog = b"\x00\x14" + pkh
        sh = hashlib.new("ripemd160", hashlib.sha256(prog).digest()).digest()
        for spk in prog, b"\xa9\x14" + sh + b"\x87", b"\x00\x14" + bytes(20):
            q = random_plan(n_in, n_out, spk)
            r = both("p2wpkh", lambda l: out(l, "sighash_bip143_p2wpkh", 32, q, i, pkh))
            assert r[0] == (i < n_in and spk[-20:] != bytes(20))
        ws = R.randbytes(R.choice([1, 71, 252, 253, 520]))
        prog = b"\x00\x20" + hashlib.sha256(ws).digest()
        sh = hashlib.new("ripemd160", hashlib.sha256(prog).digest()).digest()
        wscript = struct.pack("<H", len(ws)) + ws.ljust(520, b"\0")
        for spk in prog, b"\xa9\x14" + sh + b"\x87", b"\x00\x20" + bytes(32):
            q = random_plan(n_in, n_out, spk)
            r = both("p2wsh", lambda l: out(l, "sighash_bip143_p2wsh", 32, q, i, wscript))
            assert r[0] == (i < n_in and spk[-20:] != bytes(20))
    for n in (0, 1, 55, 56, 64, 111, 112, 127, 128, 129, 1000):
        h160(R.randbytes(n))


def key_functions():
    signers = [NativeSigner(own), NativeSigner(wally)]

    def each(what, f):
        a, b = (attempt(f, s) for s in signers)
        same(what, a, b)
        return a

    for n in range(12):
        testnet, ent = bool(n & 1), R.randbytes(R.choice([16, 32]))
        for s in signers:
            s.init(testnet=testnet)
        words = BIP39.encode() if n == 0 else bytes(each("mnemonic", lambda s: s.mnemonic_from_entropy(bytearray(ent))))
        pw = R.choice([b"", b"TREZOR", "é".encode() * 60, R.randbytes(200).hex().encode()])
        each("seed", lambda s: s.seed_from_mnemonic(bytearray(words), bytearray(pw)) and s.fingerprint)
        if n == 0 and not pw:
            assert signers[1].fingerprint == "73c5da0a"
        for purpose in 44, 45, 48, 49, 84, 86:
            account = R.choice([0, 1, 2**31 - 1, 2**31])
            each("xpub", lambda s: s.xpub(purpose, account))
            for chain, index in (0, 0), (1, R.randrange(100000)):
                each("address", lambda s: s.address(purpose, account, chain, index))
                each("message", lambda s: s.message_review(b"hello %d" % index, purpose, account, chain, index) and s.message_sign())
        for _ in range(6):
            path = [R.choice([0, 2**31, R.getrandbits(32)]) for _ in range(R.randrange(1, 9))]
            each("path xpub", lambda s: s.path_xpub(path))
        for w in 12, 18, 24:
            each("bip85", lambda s: s.bip85_mnemonic(w, 7 * n))
        each("account cbor", lambda s: s.account_cbor(0))
        addr = signers[0].address(84, 0, 1, 37)
        assert each("find address", lambda s: s.find_address(addr)) == (1, 37)
    each("electrum", lambda s: s.seed_from_electrum(bytearray(
        b"wild father tree among universe such mobile favorite target dynamic credit identify")) and s.xpub(84))
    for s in signers:
        s.unload()


def psbts(files):
    parser = open(os.path.join(ROOT, "src/seedsigner/resources/bitwasm/parser-no-ur.wasm"), "rb").read()
    P = wamr.Instance(parser)
    signers, signed = [NativeSigner(own), NativeSigner(wally)], 0
    for f in files:
        raw = open(f, "rb").read()
        if len(raw) > P.parser_input_cap():
            continue
        at = P.parser_input()
        P.memory[at:at + len(raw)] = raw
        if P.parser_parse(len(raw), 0x73C5DA0A):
            continue
        plan = bytes(P.memory[P.parser_plan():P.parser_plan() + PLAN_SIZE])
        prev = []
        for i in range(plan[PLAN_N_INPUTS]):
            n, off = P.parser_prevtx_len(i), at + P.parser_prevtx_off(i)
            prev.append(bytes(P.memory[off:off + n]) if n else None)
        nonces = bytes(P.memory[P.parser_nonces():P.parser_nonces() + 16 * 33])
        for testnet in False, True:
            for optional in False, True:
                got = []
                for s in signers:
                    s.init(testnet=testnet, prevtx_optional=optional).seed_from_mnemonic(bytearray(BIP39.encode()))
                    r = attempt(lambda: s.set_plan(plan).set_prevtxs(prev))
                    r = [attempt(s.review)]
                    r += [attempt(s.display), attempt(s.sign, nonces)]
                    got.append(r)
                same(f"{os.path.basename(f)} testnet={testnet} optional={optional}", *got)
                signed += isinstance(got[0][2], list)
    print(f"{signed} signings of {len(files)} PSBTs equal")
    assert signed


primitives()
key_functions()
psbts(sorted(glob.glob(os.path.join(sys.argv[3], "*.psbt"))))
peak = ctypes.c_size_t.in_dll(wally, "signer_wally_peak").value
print(f"{count} comparisons equal; libwally used at most {peak} bytes of its heap")
