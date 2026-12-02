#!/bin/sh
# The web oscilloscope on http://localhost:8203/ (WebUSB needs https or
# localhost; decoder.wasm needs http, not file://). Python 3 only.
cd "$(dirname "$0")"
PORT=${1:-8203}
echo "DS203 WebUSB v4: http://localhost:$PORT/  (Ctrl+C to stop)"
( sleep 1; xdg-open "http://localhost:$PORT/" 2>/dev/null || open "http://localhost:$PORT/" 2>/dev/null ) >/dev/null 2>&1 &
exec python3 -m http.server "$PORT" --bind 127.0.0.1
