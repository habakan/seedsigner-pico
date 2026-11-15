# SeedSigner as `make -C pico py` leaves it, frozen as into the firmware, and the page's own glue (py/)
freeze("../../../build/pico/py")
freeze("../py")
