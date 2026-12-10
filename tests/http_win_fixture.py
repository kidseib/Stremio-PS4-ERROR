"""Local server for the headless Windows HTTP self-test.

It starts two plain HTTP servers on different ports (so a redirect can cross
an origin) and, when the test certificate is present, a third HTTP server with
TLS using a self-signed certificate. The test executable gets their base URLs;
no account, internet access or fixed public URL is needed.
"""

import http.server
import os
import socket
import ssl
import subprocess
import sys
import threading

HERE = os.path.dirname(os.path.abspath(__file__))
CERT = os.path.join(HERE, 'fixtures', 'http_test_cert.pem')


class Fixture(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    cross = ''

    def log_message(self, *_):
        pass

    def send(self, status, data=b'', **headers):
        self.send_response(status)
        for name, value in headers.items():
            self.send_header(name.replace('_', '-'), value)
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        if data:
            try:
                self.wfile.write(data)
            except (BrokenPipeError, ConnectionResetError):
                pass

    def do_GET(self):
        if self.path == '/ok':
            self.send(200, b'ok')
        elif self.path == '/headers':
            lines = ''.join(f'{name.lower()}: {value}\r\n' for name, value in self.headers.items())
            self.send(200, lines.encode('utf-8'))
        elif self.path == '/redirect-same':
            self.send(302, b'', Location='/headers')
        elif self.path == '/redirect-cross':
            self.send(302, b'', Location=self.cross + '/headers')
        elif self.path == '/missing':
            self.send(404, b'missing')
        elif self.path == '/large':
            self.send(200, b'x' * 100)
        elif self.path == '/cut':
            # Content-Length promises 100 bytes, then the connection closes.
            self.send_response(200)
            self.send_header('Content-Length', '100')
            self.end_headers()
            self.wfile.write(b'0123456789')
            self.wfile.flush()
            self.close_connection = True
            try:
                self.connection.shutdown(socket.SHUT_RDWR)
                self.connection.close()
            except OSError:
                pass
        elif self.path == '/range':
            self.send(206, b'cde', Content_Range='bytes 2-4/6')
        elif self.path == '/range-redirect':
            self.send(302, b'', Location='/range')
        elif self.path == '/wrong-offset':
            self.send(206, b'abc', Content_Range='bytes 0-2/6')
        elif self.path == '/full':
            self.send(200, b'abcdef')
        elif self.path == '/denied':
            self.send(403, b'bad')
        else:
            self.send(404, b'?')

    def do_POST(self):
        length = int(self.headers.get('Content-Length', '0'))
        body = self.rfile.read(length)
        if self.path == '/echo':
            self.send(200, body)
        else:
            self.send(404, b'?')


class Server(http.server.ThreadingHTTPServer):
    daemon_threads = True


def start(tls=False):
    server = Server(('127.0.0.1', 0), Fixture)
    if tls:
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.load_cert_chain(CERT)
        server.socket = context.wrap_socket(server.socket, server_side=True)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server


def unused_port():
    probe = socket.socket()
    probe.bind(('127.0.0.1', 0))
    port = probe.getsockname()[1]
    probe.close()
    return port


def main():
    if len(sys.argv) < 2:
        print('usage: http_win_fixture.py <test-executable>', file=sys.stderr)
        return 2
    first = start()
    second = start()
    Fixture.cross = f'http://127.0.0.1:{second.server_port}'
    tls_server = start(tls=True) if os.path.exists(CERT) else None
    base = f'http://127.0.0.1:{first.server_port}'
    closed = f'http://127.0.0.1:{unused_port()}'
    tls = f'https://127.0.0.1:{tls_server.server_port}' if tls_server else ''
    args = [sys.argv[1], '--base', base, '--cross', Fixture.cross, '--closed', closed]
    if tls:
        args += ['--tls', tls]
    if os.environ.get('PRISM_HTTP_TEST_PUBLIC') == '1':
        args += ['--public', 'https://example.com/']
    try:
        done = subprocess.run(args, timeout=60)
    finally:
        for server in (first, second, tls_server):
            if server:
                server.shutdown()
                server.server_close()
    if done.returncode != 0:
        return done.returncode
    print('Local HTTP self-test passed: GET, POST, headers, redirects, ranges, errors')
    return 0


if __name__ == '__main__':
    sys.exit(main())
