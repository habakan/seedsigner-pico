"""bitwasm_signer.wamr on MicroPython, as the browser simulator swaps in the browser's WebAssembly.
Instance(None) is the signer linked into the firmware; Instance(wasm) runs a module on _wamr. A SIGNER=wally build has
no WAMR: Instance(LIBWALLY_PARSER) is parser.wasm's exports over libwally, linked in too."""
import _bitwasm

LIBWALLY_PARSER = "libwally" if _bitwasm.WALLY else None
if LIBWALLY_PARSER:
    import _wally as _parser
else:
    import _wamr as _parser
pool_info = _parser.pool_info


class Instance:
    def __init__(self, wasm, lib_path=None):
        self._native = True
        if wasm is None:
            self._e = _bitwasm
        elif LIBWALLY_PARSER:
            self._e = _parser
        else:
            self._e = _parser.Instance(wasm)
            self._native = False
        self.memory = self._e.memory()

    def alive(self):
        """False once the camera or a newer Instance has taken the parser's pool."""
        return self._e is _bitwasm or self._e.alive()

    def __getattr__(self, name):
        if self._native:
            return getattr(self._e, name)
        call = self._e.call
        return lambda *args: call(name, *args)
