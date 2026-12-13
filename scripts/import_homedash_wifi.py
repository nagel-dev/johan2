#!/usr/bin/env python3
"""Copy only HomeDash Wi-Fi settings into ignored local build defaults."""
import argparse
import json
from pathlib import Path
import tempfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("source", type=Path, help="Path to HomeDash sdkconfig")
args = parser.parse_args()
values = {}
for line in args.source.read_text().splitlines():
    key, separator, value = line.partition("=")
    if separator and key in ("CONFIG_HOMEDASH_WIFI_SSID", "CONFIG_HOMEDASH_WIFI_PASSWORD"):
        values[key] = json.loads(value)
ssid = values.get("CONFIG_HOMEDASH_WIFI_SSID", "")
password = values.get("CONFIG_HOMEDASH_WIFI_PASSWORD", "")
if not ssid or ssid == "your_ssid" or password == "your_password":
    parser.error("HomeDash Wi-Fi settings are missing or still placeholders")
output = Path(__file__).resolve().parents[1] / "sdkconfig.local"
settings = {
    "CONFIG_JOHAN2_WIFI_SSID": ssid,
    "CONFIG_JOHAN2_WIFI_PASSWORD": password,
}
if output.exists():
    lines = [line for line in output.read_text().splitlines() if line.partition("=")[0] not in settings]
else:
    lines = ["# Private Wi-Fi defaults imported from HomeDash; do not commit."]
lines.extend(f"{key}={json.dumps(value)}" for key, value in settings.items())
target = tempfile.NamedTemporaryFile(mode="w", dir=output.parent, prefix=".sdkconfig.local.", delete=False)
temporary = Path(target.name)
try:
    with target:
        target.write("\n".join(lines) + "\n")
    temporary.replace(output)
finally:
    temporary.unlink(missing_ok=True)
print("Imported Wi-Fi settings into sdkconfig.local (values hidden).")
