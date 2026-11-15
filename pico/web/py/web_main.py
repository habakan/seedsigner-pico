# main.py for the web page: the buttons are the page's keys (js.seedsigner.pressed), the camera finds no code
# yet, and _gfx draws to its canvas. Otherwise SeedSigner starts as on the Pico
import sys
import js


class Pin:
    IN, OUT, PULL_UP, PULL_DOWN = 0, 1, 2, 3

    def __init__(self, gp, *args, **kwargs):
        self.gp = gp

    def value(self, v=None):
        return 0 if js.seedsigner.pressed(self.gp) else 1


class machine:  # MicroPython cannot make a module object here; a class serves for "from machine import Pin"
    Pin = Pin


class _camera:
    _frame = bytes(240 * 240 * 2)

    def open():
        pass

    close = capture = open

    def read(budget=0):
        return None

    def frame():
        return _camera._frame

    def stats():
        return (0, 0, 0)


sys.modules["machine"], sys.modules["_camera"] = machine, _camera
import pico_boot
# The page's demo: qr_inject.txt, if the page wrote one, stands in for the camera (camera.py), as in the tests
try:
    import seedsigner.hardware.camera as _cam
    _cam._inject = open("qr_inject.txt")
except OSError:
    pass
from seedsigner.controller import Controller
Controller.get_instance().start()
