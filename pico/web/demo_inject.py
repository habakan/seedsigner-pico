"""The web page's camera: psbt_cases.py's p2wpkh_2in as UR frames, then the test seed's SeedQR, as psbt_flow.py
writes them for the device. .venv/bin/python pico/web/demo_inject.py OUT.txt"""
import pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "tests"))
import psbt_cases
from psbt_flow import SEEDQR, frames

# The cases share one random stream, so each is built in order, as psbt_cases.py's own run does
for name, kinds in psbt_cases.CASES.items():
    raw = psbt_cases.build(kinds, name not in psbt_cases.NO_CHANGE)
    if name == "p2wpkh_2in":
        break
pathlib.Path(sys.argv[1]).write_text("\n".join(frames(raw) + ["---", SEEDQR, "---"]) + "\n")
