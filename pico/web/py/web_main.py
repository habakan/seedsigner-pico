# main.py for the web page: the buttons are the page's keys (js.seedsigner.pressed), the camera finds no code
# yet, and _gfx draws to its canvas. Otherwise SeedSigner starts as on the Pico
import sys
import _thread
import js

_main = _thread.get_ident()


class Home(BaseException):  # not an Exception, so SeedSigner's handlers let it through to the loop below
    pass


class Pin:
    IN, OUT, PULL_UP, PULL_DOWN = 0, 1, 2, 3

    def __init__(self, gp, *args, **kwargs):
        self.gp = gp

    def value(self, v=None):
        if _thread.get_ident() == _main and js.seedsigner.takeHome():
            raise Home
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
import seedsigner.hardware.camera as _cam
from seedsigner.controller import Controller
from seedsigner.models.threads import BaseThread
from seedsigner.views.screensaver import OpeningSplashView
from seedsigner.views.view import Destination

_threads = []
_start, _run = BaseThread.start, Destination.run


def _tracked(self):
    _threads.append(self)
    _start(self)


def _reported(self):
    js.seedsigner.view(self.View_cls.__name__)
    return _run(self)


controller = Controller.get_instance()
BaseThread.start, Destination.run = _tracked, _reported
# The page draws a frame at once, where the device takes 88 ms for a full screen (docs/pico.md, qr_show.py);
# held to that, the screensaver, which moves its logo every frame, keeps the device's speed
import time
from seedsigner.gui.renderer import Renderer
_disp = Renderer.get_instance().disp
_show, _due = _disp.show_image, time.ticks_ms()


def _paced(*args, **kwargs):
    global _due
    time.sleep_ms(max(0, time.ticks_diff(_due, time.ticks_ms())))
    _due = time.ticks_add(time.ticks_ms(), 88)
    return _show(*args, **kwargs)


_disp.show_image = _paced
while True:
    # The page's demo: qr_inject.txt, if the page wrote one, stands in for the camera (camera.py), as in the tests
    try:
        _cam._inject, _cam._inject_mid = open("qr_inject.txt"), False
    except OSError:
        pass
    try:
        controller.start()
    except Home:
        pass
    # A screen's threads (spinners, animated QRs) end with the screen, which Home skipped
    for t in _threads:
        t.stop()
    _threads.clear()
    controller.storage.seeds.clear()
    controller.storage.clear_pending_seed()
    OpeningSplashView.run = lambda self: None
