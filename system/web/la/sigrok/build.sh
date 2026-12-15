#!/bin/sh
# decoders.zip (sigrokdecode.py + decoders/ of libsigrokdecode) and
# decoders.json (their description for the page), then the test with CPython.
#   ./build.sh            (git, python3, zip)
set -e
cd "$(dirname "$0")"
SRD_COMMIT=71f451443029322d57376214c330b518efd84f88   # libsigrokdecode master of 2024-10-01
W=$(mktemp -d)
git clone -q https://github.com/sigrokproject/libsigrokdecode.git "$W/srd"
git -C "$W/srd" checkout -q $SRD_COMMIT
rm -f decoders.zip
(cd "$W/srd" && find decoders -name __pycache__ -prune -o -type f -print | sort | zip -q -X -9 "$OLDPWD/decoders.zip" -@)
zip -q -X -9 decoders.zip sigrokdecode.py
python3 gen_meta.py "$W/srd/decoders" > decoders.json
python3 test/test_srd.py "$W/srd/decoders" decoders.json > "$W/test.txt" || { cat "$W/test.txt"; exit 1; }
tail -1 "$W/test.txt"
rm -rf "$W"
ls -l decoders.zip decoders.json
