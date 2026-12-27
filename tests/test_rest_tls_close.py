"""Count complete REST requests when TLS closes without an HTTP response."""
import http.server
import json
import os
from pathlib import Path
import ssl
import subprocess
import sys
import tempfile
import threading


class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def close_after_request(self):
        length = int(self.headers.get("Content-Length", 0))
        body = self.rfile.read(length)
        assert len(body) == length
        if self.command in ("POST", "PATCH", "PUT"):
            assert json.loads(body)
        self.server.requests.append((self.command, self.path))
        # Send close_notify after reading the whole request, without a status line.
        self.close_connection = True
        self.connection.unwrap().close()

    do_POST = do_PATCH = do_PUT = do_DELETE = do_GET = close_after_request


class Server(http.server.HTTPServer):
    def handle_error(self, request, client_address):
        self.failures.append(sys.exc_info()[1])


with tempfile.TemporaryDirectory() as tmp, Server(("127.0.0.1", 0), Handler) as server:
    cert, key = Path(tmp, "cert.pem"), Path(tmp, "key.pem")
    subprocess.run([
        sys.argv[2], "req", "-x509", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:P-256",
        "-nodes", "-days", "1", "-subj", "/CN=localhost", "-addext", "subjectAltName=IP:127.0.0.1",
        "-keyout", key, "-out", cert,
    ], check=True)
    tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    # Keep TLS 1.3 session tickets from waking the probe before close_notify.
    tls.num_tickets = 0
    tls.load_cert_chain(cert, key)
    server.socket = tls.wrap_socket(server.socket, server_side=True)
    server.requests, server.failures = [], []
    worker = threading.Thread(target=server.serve_forever, daemon=True)
    worker.start()
    url = f"https://127.0.0.1:{server.server_port}"
    env = dict(os.environ, SSL_CERT_FILE=str(cert), ALPACA_MARKETS_KEY_ID="fixture-key",
               ALPACA_MARKETS_SECRET_KEY="fixture-secret", ALPACA_MARKETS_TRADING_URL=url,
               ALPACA_MARKETS_DATA_URL=url)
    try:
        subprocess.run([sys.argv[1], "tls_close"], env=env, check=True, timeout=12)
    finally:
        server.shutdown()
        worker.join()
    assert not server.failures, server.failures
    assert server.requests == [
        ("POST", "/v2/orders"),
        ("PATCH", "/v2/orders/fixture"),
        ("PUT", "/v2/watchlists/fixture"),
        ("DELETE", "/v2/orders/fixture"),
        ("GET", "/v2/account"),
    ], server.requests
