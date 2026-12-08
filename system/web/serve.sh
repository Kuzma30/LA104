#!/bin/sh
# The web pages of the DS203 programs on http://localhost:8203/ (WebUSB needs https or
# localhost; la_decoder.wasm needs http, not file://). Python 3 only.
cd "$(dirname "$0")"
PORT=${1:-8203}
( sleep 1; xdg-open "http://localhost:$PORT/" 2>/dev/null || open "http://localhost:$PORT/" 2>/dev/null ) >/dev/null 2>&1 &
exec python3 serve.py "$PORT"
