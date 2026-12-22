"""Cross-check EDS defaults against firmware. This is not an EDS validator."""
import csv
import re
from pathlib import Path

root = Path(__file__).resolve().parents[1]
header = (root / "src/devicedata.h").read_text()
eds = re.sub(r"\$.*", "", (root / "eds/W6300-Virtual-IO.eds").read_text())


def value(key):
    return int(re.search(rf"\b{key}\s*(?:=\s*)?(\d+)", header)[1])


def fields(key):
    raw = re.search(rf"\b{key}\s*=\s*(.*?);", eds, re.S)[1]
    return next(csv.reader([raw.replace("\n", "")], skipinitialspace=True))


for key, macro in zip(("VendCode", "ProdType", "ProdCode", "MajRev", "MinRev"),
                      ("VENDOR_ID", "TYPE", "PRODUCT_CODE", "MAJOR_REVISION", "MINOR_REVISION")):
    assert int(fields(key)[0]) == value("OPENER_DEVICE_" + macro)
for n in range(1, 4):
    assert len(fields(f"Param{n}")) == 21
for direction in ("INPUT", "OUTPUT"):
    spec = fields("Assem" + str(value(direction + "_ID")))
    assert int(spec[2]) == value(direction + "_SIZE")
    assert sum(map(int, spec[6::2])) == int(spec[2]) * 8
for n, output in enumerate(("OUTPUT_ID", "INPUT_ONLY_ID", "LISTEN_ONLY_ID"), 1):
    conn = fields(f"Connection{n}")
    assert len(conn) == 15
    assert int(conn[3]) == (value("OUTPUT_SIZE") if n == 1 else 0)
    assert int(conn[6]) == value("INPUT_SIZE")
    assert int(conn[10]) == value("CONFIG_SIZE") == 0
    assert bytes.fromhex(conn[-1]) == bytes([32, 4, 36, value("CONFIG_ID"),
                                             44, value(output), 44, value("INPUT_ID")])
print("EDS cross-check OK")
