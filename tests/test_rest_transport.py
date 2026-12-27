"""Exercise the real REST transport (keep-alive, retries, encoding, writes) with loopback only."""
import http.server
import json
import os
import subprocess
import sys
import threading
import time


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    attempts = 0
    mode = ""
    posted_bodies = []

    def log_message(self, *args):
        pass

    def do_GET(self):
        type(self).attempts += 1
        assert self.headers["APCA-API-KEY-ID"] == "fixture-key"
        assert self.headers["APCA-API-SECRET-KEY"] == "fixture-secret"
        if self.mode == "query":
            expected = [
                "/v2/orders:by_client_order_id?client_order_id=a%26nested%3Dtrue",
                "/v2/positions/BTC%2FUSD%3Fx%3D1",
                "/v2/calendar?start=2026-10-25&end=2026-10-26",
            ]
            assert self.path == expected[self.attempts - 1], self.path
        elif self.mode == "keepalive":
            assert self.path in ("/v2/account", "/v2/clock"), self.path
        elif self.mode == "order_and_v2":
            assert self.path in (
                "/v1beta3/crypto/us/latest/orderbooks?symbols=BTC%2FUSD",
                "/v1beta3/crypto/us/latest/orderbooks?symbols=BTC/USD",
            ), self.path
            body = json.dumps({
                "orderbooks": {
                    "BTC/USD": {
                        "t": "2026-01-01T00:00:00Z",
                        "b": [{"p": 95000.5, "s": 0.25}],
                        "a": [{"p": 95001.0, "s": 0.5}],
                    }
                }
            }).encode()
            self.reply(200, body, keep_alive=True)
            return
        elif self.mode == "reused_timeout":
            assert self.path in ("/v2/clock", "/v2/account"), self.path
            if self.path == "/v2/clock":
                self.reply(200, b'{"is_open":true,"timestamp":"2026-01-01T10:00:00Z"}', keep_alive=True)
                return
            time.sleep(2)
            self.close_connection = True
            return
        elif self.mode in ("no_retries", "reconnect_budget", "retry_then_stale", "cold_retry_then_stale"):
            cold = self.mode == "cold_retry_then_stale"
            if not cold and self.attempts == 1:
                assert self.path == "/v2/clock", self.path
                self.reply(200, b'{"is_open":true,"timestamp":"2026-01-01T10:00:00Z"}', keep_alive=True)
                return
            assert self.path == "/v2/account", self.path
            retry_first = self.mode in ("retry_then_stale", "cold_retry_then_stale")
            account_attempt = self.attempts if cold else self.attempts - 1
            if retry_first and account_attempt == 1:
                self.reply(503, keep_alive=True)
                return
            if account_attempt == (2 if retry_first else 1):
                # Close the pooled connection after reading the next GET.
                self.close_connection = True
                return
            if retry_first:
                self.reply(200, b'{"id":"acct-1","status":"ACTIVE"}')
            else:
                self.reply(503)
            return
        elif self.mode == "stale_keepalive":
            assert self.path in ("/v2/clock", "/v2/account"), self.path
            if self.path == "/v2/clock":
                # Claim keep-alive in response headers, then close the socket immediately so the
                # next pooled request sees a stale keep-alive socket and reconnects transparently.
                self.send_response(200)
                body = b'{"is_open":true,"timestamp":"2026-01-01T10:00:00Z"}'
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(body)))
                self.send_header("Connection", "keep-alive")
                self.end_headers()
                self.wfile.write(body)
                self.wfile.flush()
                self.close_connection = True
                return
            self.reply(200, b'{"id":"acct-1","status":"ACTIVE"}', keep_alive=True)
            return
        elif self.mode == "non_object_json":
            self.reply(200, b"[]", keep_alive=True)
            return
        else:
            assert self.path == "/v2/account", self.path
        if self.mode == "timeout":
            time.sleep(2)
            # The client has timed out. Writing now can raise WSAECONNABORTED.
            self.close_connection = True
            return
        if self.mode == "retry" and self.attempts == 1:
            status = 429
            extra_headers = {"Retry-After": "0"}
        elif self.mode == "retry" and self.attempts == 2:
            status = 503
            extra_headers = None
        else:
            status = 200
            extra_headers = None
        if self.path.startswith("/v2/calendar"):
            body = b"[]"
        elif self.path == "/v2/clock":
            body = b'{"is_open":true,"timestamp":"2026-01-01T10:00:00Z"}'
        else:
            body = b'{"id":"acct-1","status":"ACTIVE"}'
        self.reply(status, body, keep_alive=(self.mode == "keepalive"), extra_headers=extra_headers)

    def do_POST(self):
        type(self).attempts += 1
        if self.mode == "non_object_json":
            assert self.path == "/v2/positions/AAPL/exercise", self.path
            self.reply(204, b"", keep_alive=True)
            return
        assert self.path == "/v2/orders", self.path
        length = int(self.headers.get("Content-Length", "0"))
        raw = self.rfile.read(length)
        payload = json.loads(raw.decode())
        type(self).posted_bodies.append(payload)
        resp = {
            "id": f"ord-{self.attempts}",
            "symbol": payload["symbol"],
            "notional": payload.get("notional", ""),
            "qty": payload.get("qty", ""),
            "side": payload["side"],
            "type": payload["type"],
            "time_in_force": payload["time_in_force"],
            "status": "accepted",
        }
        self.reply(200, json.dumps(resp).encode(), keep_alive=True)

    def do_DELETE(self):
        type(self).attempts += 1
        assert self.path == "/v2/orders/fixture", self.path
        self.reply(503)

    def reply(self, status, body=b"{}", keep_alive=False, extra_headers=None):
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Connection", "keep-alive" if keep_alive else "close")
        if extra_headers:
            for key, value in extra_headers.items():
                self.send_header(key, value)
        self.end_headers()
        if not keep_alive:
            self.close_connection = True
        try:
            self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError):
            pass


class Server(http.server.ThreadingHTTPServer):
    failures = []
    accepted_connections = 0

    def get_request(self):
        sock, addr = super().get_request()
        self.accepted_connections += 1
        return sock, addr

    def handle_error(self, request, client_address):
        self.failures.append(sys.exc_info()[1])


server = Server(("127.0.0.1", 0), Handler)
worker = threading.Thread(target=server.serve_forever, daemon=True)
worker.start()
environment = dict(os.environ)
environment.update(
    ALPACA_MARKETS_KEY_ID="fixture-key",
    ALPACA_MARKETS_SECRET_KEY="fixture-secret",
    ALPACA_MARKETS_TRADING_URL=f"http://127.0.0.1:{server.server_port}",
    ALPACA_MARKETS_DATA_URL=f"http://127.0.0.1:{server.server_port}",
    ALPACA_MARKETS_STREAM_URL="ws://127.0.0.1/unused",
)
try:
    for mode, expected in [
        ("retry", 3), ("write", 1), ("timeout", 1), ("query", 3), ("keepalive", 6),
        ("order_and_v2", 3), ("non_object_json", 5), ("reused_timeout", 2),
        ("stale_keepalive", 2), ("no_retries", 2), ("reconnect_budget", 3), ("retry_then_stale", 4),
        ("cold_retry_then_stale", 3),
    ]:
        Handler.mode, Handler.attempts, Handler.posted_bodies = mode, 0, []
        server.accepted_connections = 0
        subprocess.run([sys.argv[1], mode], env=environment, check=True, timeout=8)
        assert Handler.attempts == expected, (mode, Handler.attempts)
        assert not server.failures, server.failures
        if mode == "keepalive":
            assert server.accepted_connections == 1, f"Expected 1 reused TCP connection, got {server.accepted_connections}"
        if mode == "order_and_v2":
            assert len(Handler.posted_bodies) == 2
            assert Handler.posted_bodies[0]["symbol"] == "AAPL"
            assert Handler.posted_bodies[0]["notional"] == "1.00"
            assert Handler.posted_bodies[1]["symbol"] == "BTC/USD"
            assert Handler.posted_bodies[1]["notional"] == "1.00"
            assert Handler.posted_bodies[1]["time_in_force"] == "gtc"
finally:
    server.shutdown()
    server.server_close()
    worker.join()
