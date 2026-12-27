#!/usr/bin/env bash
# Builds both plugins and packs the release zips.
#   bash build.sh <folder of Akai's MPC Plugin SDK 1.2>
# The sources are copied into <SDK>/plugins/, everything is built there, and the zips end up in dist/ here.
# Needs Python 3.9+ with Pillow, a C++17 compiler and zip. See the SDK's GETTING_STARTED.md.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
[ $# -eq 1 ] && [ -f "$1/tools/build.py" ] || { sed -n '2,5p' "$0"; exit 1; }
SDK=$(cd "$1" && pwd)
VERSION=$(python3 -c "import json,sys; print(json.load(open(sys.argv[1]))['version'])" "$HERE/Anginotron/plugin.json")

for p in Anginotron AnginotronOut; do
  mkdir -p "$SDK/plugins/$p"
  cp -R "$HERE/$p/." "$SDK/plugins/$p/"
done
cd "$SDK"
# The pictures and pages are drawn by scripts. skins.py needs the parameter list that the first build writes.
python3 plugins/Anginotron/art.py
for p in Anginotron AnginotronOut; do
  python3 tools/build.py --target native "plugins/$p"
  python3 "plugins/$p/skins.py"
  python3 tools/build.py "plugins/$p"
  python3 tools/validate.py "plugins/$p"
done

# One zip for each plugin, and one with both to copy to the MPC by hand.
OUT_VERSION=$(python3 -c "import json,sys; print(json.load(open(sys.argv[1]))['version'])" "$HERE/AnginotronOut/plugin.json")
STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT
A="yourmind music - VST - Anginotron"
O="$A OUT"
cp -R "plugins/Anginotron/build/$A" "plugins/AnginotronOut/build/$O" "$STAGE/"
for f in "$A" "$O"; do cp "$HERE/LICENSE" "$HERE/NOTICE.txt" "$STAGE/$f/"; done
cp "$HERE/docs/INSTALL.txt" "$HERE/docs/MANUAL.md" "$HERE/LICENSE" "$HERE/NOTICE.txt" "$STAGE/"
mkdir -p "$HERE/dist"
cd "$STAGE"
rm -f "$HERE"/dist/*.zip
zip -qr "$HERE/dist/Anginotron-$VERSION-mpc-sdk.zip" "$A"
zip -qr "$HERE/dist/Anginotron-OUT-$OUT_VERSION-mpc-sdk.zip" "$O"
zip -qr "$HERE/dist/Anginotron-and-OUT-$VERSION.zip" .
ls "$HERE/dist"
