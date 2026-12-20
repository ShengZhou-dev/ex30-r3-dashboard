"""Check one serial capture per R3 reset, including failures before app_main."""
from pathlib import Path
import re
import sys


def check_boot(path):
    log = path.read_text(errors="replace")
    fault = re.search(r"Guru Meditation|panic'ed|abort\(\)|assert failed|BLE startup:|Backtrace:", log)
    if fault:
        raise ValueError(f"{path.name}: {fault.group()} (even if the next boot succeeded)")
    if len(re.findall(r"^rst:0x", log, re.M)) != 1:
        raise ValueError(f"{path.name}: expected exactly one reset")
    checkpoints = (
        "EX30 GX R3 V0.5.9",
        "First 1280x400 dashboard frame presented, page=0 clockwise=0",
        "HCI over SDIO",
        "Advertising EX30 GPS",
        "MC+ startup:",
    )
    offset = 0
    for marker in checkpoints:
        pos = log.find(marker, offset)
        if pos < 0:
            raise ValueError(f"{path.name}: missing or out of order: {marker}")
        offset = pos + len(marker)


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit("usage: check_boot.py capture-1.log [capture-2.log ...]")
    for arg in sys.argv[1:]:
        check_boot(Path(arg))
    print(f"{len(sys.argv)-1} clean R3 boots: Drive, C5 HCI, GPS advertising and MC+ startup")
