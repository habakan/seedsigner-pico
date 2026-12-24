# RPi.GPIO as SeedSigner's buttons use it, on the Pico. The Pi's header pins (BOARD numbering) map to
# bitwasm-signer-pico's board_pins.h: the joystick and KEY1-3 where a Pi HAT has them
from machine import Pin
try:
    import _touch  # a board with a touch screen for its buttons, whose pins are the LCD's and the camera's
except ImportError:
    _touch = None

BOARD, BCM = 10, 11
IN, OUT = 1, 0
PUD_UP, PUD_DOWN, PUD_OFF = 22, 21, 20
LOW, HIGH = 0, 1
RPI_INFO = {"P1_REVISION": 3}
HAS_TAPS = _touch is not None  # buttons.py asks for taps on the screen too

BOARD_TO_GP = {
    31: 13,  # KEY_UP
    35: 17,  # KEY_DOWN
    29: 20,  # KEY_LEFT
    37: 22,  # KEY_RIGHT
    33: 26,  # KEY_PRESS
    40: 27,  # KEY1
    38: 28,  # KEY2
    36: 1,   # KEY3
}

_pins = {}


def setmode(mode):
    if mode != BOARD:
        raise ValueError("only BOARD numbering is mapped")


def setwarnings(flag):
    pass


def setup(channel, direction, pull_up_down=PUD_OFF, initial=None):
    if _touch:
        return
    gp = BOARD_TO_GP[channel]
    if direction == IN:
        pull = Pin.PULL_UP if pull_up_down == PUD_UP else Pin.PULL_DOWN if pull_up_down == PUD_DOWN else None
        _pins[channel] = Pin(gp, Pin.IN, pull)
    else:
        _pins[channel] = Pin(gp, Pin.OUT, value=initial or 0)


# Development only (make device-install-dev): keys typed over USB serial press buttons, and "s" prints the
# framebuffer, so a flow can be driven and watched from a computer. Off, a signer takes no USB input
serial_keys = False
SERIAL_KEYS = {"u": 31, "d": 35, "l": 29, "r": 37, "p": 33, "1": 40, "2": 38, "3": 36}
_poll, _pressed, _until, _queue, _taps, _hover = None, None, 0, [], [], None
# Only core0's main thread (ident 1 on the rp2 port) reads them: a toast's thread on core1 also reads the
# buttons, and holds the screen's lock that a screenshot takes
MAIN_IDENT = 1


def _serial(channel):
    """True once for each key typed over USB serial, the first time a screen reads `channel`."""
    global _poll, _pressed, _until, _hover
    import _thread, sys, time
    if _thread.get_ident() != MAIN_IDENT:
        return _pressed == channel
    if _poll is None:
        import select
        _poll = select.poll()
        _poll.register(sys.stdin, select.POLLIN)
    while _poll.poll(0):
        ch = sys.stdin.read(1)
        if ch == "s":
            import binascii
            from seedsigner.hardware.displays.ST7789 import screenshot
            import gc
            gc.collect()
            import micropython
            from bitwasm_signer.wamr import pool_info
            micropython.mem_info()  # its last line has the largest free block, in 16-byte blocks
            print("free", gc.mem_free(), "wamr", pool_info())  # the heap, after the screen just drawn
            if "pico_boot" in sys.modules:
                print("ur errors", sys.modules["pico_boot"].ur_errors)
            print("<<FB")
            screenshot(lambda part: print(binascii.b2a_base64(part, newline=False).decode()))
            print("FB>>")
        elif ch in "th":  # a tap, or a finger held down: x and y, three digits each
            at = sys.stdin.read(6)
            at = int(at[:3]), int(at[3:])
            _hover = at if ch == "h" else None
            if ch == "t":
                _taps.append(at)
        elif ch in SERIAL_KEYS:
            _queue.append(SERIAL_KEYS[ch])
    now = time.ticks_ms()
    if _pressed is not None and time.ticks_diff(now, _until) >= 2000:  # a screen not reading it lets go
        _pressed, _until = None, now
    if _pressed is None and _queue and time.ticks_diff(now, _until) >= 0:
        _pressed, _until = _queue.pop(0), now
    if _pressed == channel:
        # Read once, then up for 300 ms: held through a redraw it would repeat, and buttons.py takes the
        # same key again only 250 ms after the last
        _pressed, _until = None, time.ticks_add(now, 300)
        return True
    return False


def input(channel):
    if serial_keys and _serial(channel):
        return LOW
    if _touch:
        return LOW if SERIAL_KEYS.get(chr(_touch.key())) == channel else HIGH
    return _pins[channel].value()


def tap():
    """The (x, y) of the next tap on the screen, or None."""
    return _taps.pop(0) if _taps else _touch.tap()


def hover():
    """The (x, y) of a finger that has not lifted yet, or None."""
    return _hover or _touch.hover()


def drop_taps():
    _taps.clear()
    _touch.drop()


def touched():
    return _touch.down() is not None


def output(channel, value):
    _pins[channel].value(value)


def cleanup(*args):
    pass
