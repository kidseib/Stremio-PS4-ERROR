import http.server
import subprocess
import sys
import threading

class Fixture(http.server.BaseHTTPRequestHandler):
    posts = []

    def log_message(self, *_):
        pass

    def send(self, status, data, **headers):
        self.send_response(status)
        for name, value in headers.items():
            self.send_header(name.replace('_', '-'), value)
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        try:
            self.wfile.write(data)
        except (BrokenPipeError, ConnectionResetError):
            pass

    def do_GET(self):
        if self.path == '/redirect':
            self.send(302, b'redirect', Location='/ok')
        elif self.path == '/denied':
            self.send(403, b'bad')
        elif self.path == '/full':
            self.send(200, b'abcdef')
        elif self.path == '/ok':
            assert self.headers['Range'] == 'bytes=2-4'
            self.send(206, b'cde', Content_Range='bytes 2-4/6')
        elif self.path == '/wrong-offset':
            self.send(206, b'abc', Content_Range='bytes 0-2/6')
        elif self.path == '/cut':
            # A truncated body: the client must report failure, not a short success.
            self.send_response(200)
            self.send_header('Content-Length', '100')
            self.end_headers()
            self.wfile.write(b'0123456789')
            self.wfile.flush()
            self.close_connection = True
            self.connection.shutdown(2)
            self.connection.close()

    def do_POST(self):
        self.posts.append(self.path)
        self.rfile.read(int(self.headers.get('Content-Length', '0')))
        if self.path == '/post':
            self.send(307, b'', Location='/receiver')
        else:
            self.send(200, b'redirected')

with http.server.ThreadingHTTPServer(('127.0.0.1', 0), Fixture) as server:
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        subprocess.run([sys.argv[1], f'http://127.0.0.1:{server.server_port}'],
                       check=True, timeout=10)
        assert Fixture.posts == ['/post']
        print('Real libcurl: redirect, valid range, wrong offset, ignored range, denial, and API POST redirect passed')
    finally:
        server.shutdown()
