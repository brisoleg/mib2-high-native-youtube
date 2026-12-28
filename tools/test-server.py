#!/usr/bin/env python3
"""Serves the files of a folder over https (http with no certificate) for tests, with ranges and with trouble on purpose.

usage: test-server.py FOLDER PORT [CERT KEY]
In the address: ?rate=BYTES_PER_SECOND  ?drop=BYTES (breaks each connection off after so many)  ?stall=BYTES (says
nothing more after so many)  ?norange (ignores ranges)
?once (breaks the first answer for each file off in the middle)
?open=BYTES_PER_SECOND (for requests without an end, as YouTube does)  ?nototal (does not tell the size)
"""
import http.server, os, ssl, sys, time, urllib.parse


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    seen = set()

    def do_GET(self):
        url = urllib.parse.urlsplit(self.path)
        want = {k: v[0] for k, v in urllib.parse.parse_qs(url.query, keep_blank_values=True).items()}
        path = os.path.join(sys.argv[1], os.path.basename(url.path))
        if url.path == '/moved':
            self.send_response(302); self.send_header('Location', '/' + want['to']); self.send_header('Content-Length', '0')
            self.end_headers(); return
        if not os.path.isfile(path):
            self.send_error(404); return
        size = os.path.getsize(path); start = 0; end = size
        asked = self.headers.get('Range')
        if asked and 'norange' not in want:
            start, last = asked.split('=')[1].split('-'); start = int(start)
            if last: end = min(size, int(last) + 1); want.pop('open', 0)
            if start >= size: self.send_error(416); return
            self.send_response(206); self.send_header('Content-Range', f"bytes {start}-{end - 1}/{'*' if 'nototal' in want else size}")
        else: self.send_response(200)
        self.send_header('Content-Type', 'video/mp4'); self.send_header('Content-Length', str(end - start)); self.end_headers()
        rate = int(want.get('open', want.get('rate', 0))); drop = int(want.get('drop', 0)); stall = int(want.get('stall', 0)); sent = 0; begun = time.time()
        if 'once' in want and self.path not in self.seen: self.seen.add(self.path); drop = max(1, (end - start) // 2)
        with open(path, 'rb') as f:
            f.seek(start)
            while data := f.read(min(16384, end - f.tell())):
                if drop and sent + len(data) > drop: self.close_connection = True; self.connection.close(); return
                if stall and sent > stall: time.sleep(60); return
                try: self.wfile.write(data)
                except OSError: self.close_connection = True; return
                sent += len(data)
                if rate: time.sleep(max(0, begun + sent / rate - time.time()))

    def log_message(self, form, *args):
        if os.environ.get('VERBOSE'): super().log_message(form, *args)


class Server(http.server.ThreadingHTTPServer):
    daemon_threads = True
    def handle_error(self, request, address): pass


server = Server(('0.0.0.0' if os.environ.get('ANY') else '127.0.0.1', int(sys.argv[2])), Handler)
if len(sys.argv) > 4:
    c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); c.load_cert_chain(sys.argv[3], sys.argv[4])
    server.socket = c.wrap_socket(server.socket, server_side=True, do_handshake_on_connect=False)
server.serve_forever()
