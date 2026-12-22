#!/usr/bin/env python3
# The web pages of the DS203 programs on http://localhost:8203/ without browser caching:
# a new version of the page is loaded at once (python3 -m http.server lets
# the browser keep old scripts). WebUSB needs https or localhost.
import http.server, sys, os

class NoCache(http.server.SimpleHTTPRequestHandler):
    extensions_map = dict(http.server.SimpleHTTPRequestHandler.extensions_map, **{'.wasm': 'application/wasm', '.js': 'text/javascript'})

    def end_headers(self):
        self.send_header('Cache-Control', 'no-store, must-revalidate')
        self.send_header('Expires', '0')
        super().end_headers()

os.chdir(os.path.dirname(os.path.abspath(__file__)))
port = int(sys.argv[1]) if len(sys.argv) > 1 else 8203
print('DS203 web pages (LA104 OS, WebUSB): http://localhost:%d/  (Ctrl+C to stop)' % port)
# BIND=0.0.0.0: in a container (docker/compose.yml publishes the port on localhost only)
http.server.ThreadingHTTPServer((os.environ.get('BIND', '127.0.0.1'), port), NoCache).serve_forever()
