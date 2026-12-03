#!/bin/sh
# T282: the Defender core drives nothing on the slot or the IEC bus (tools/check_layer2_pins.py reads the wrapper and the host's decoupler list in host/top.v).
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
python3 "$root/tools/check_layer2_pins.py" "$root/cores/defender/layer2_defender.v" layer2_defender def_core
echo "PASS pins defender"
