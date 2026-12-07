"""Loopback-only evcc contract tests; never contacts or controls a real charger."""
import contextlib
import copy
import http.server
import json
import os
import subprocess
import sys
import threading
import time
import unittest

FIXTURE = {
    "loadpoints": [{
        "title": "Garage", "connected": True, "charging": True,
        "chargePower": 7400, "mode": "smart", "alwaysCharge": "off",
        "vehicleTitle": "Family EV", "vehicleSoc": 64,
        "chargedEnergy": 12800, "chargeDuration": 6240,
        "sessionSolarPercentage": 72,
    }],
    "pv": [{"name": "roof", "power": 5900}], "pvPower": 5900, "grid": {"power": 2100},
    "battery": {"power": 300, "soc": 78}, "homePower": 900,
}


class MockEvcc:
    def __init__(self):
        self.state = copy.deepcopy(FIXTURE)
        self.requests = []
        self.failure = None
        self.get_failure = False
        self.bad_json = False
        self.delay = 0
        self.ignore_mode = False
        self.token = "test-token"

    def handler(self):
        mock = self

        class Handler(http.server.BaseHTTPRequestHandler):
            def log_message(self, *_):
                pass

            def do_GET(self):
                self.respond(False)

            def do_POST(self):
                self.respond(True)

            def respond(self, post):
                mock.requests.append((self.command, self.path, self.headers.get("Authorization")))
                if self.headers.get("Authorization") != "Bearer " + mock.token:
                    self.send_error(401)
                    return
                if self.path == mock.failure or (not post and mock.get_failure):
                    self.send_error(500)
                    return
                if not post:
                    time.sleep(mock.delay)
                    body = b'{"broken"' if mock.bad_json else json.dumps(mock.state).encode()
                else:
                    point = mock.state["loadpoints"][0]
                    if "/alwayscharge/" in self.path:
                        point["alwaysCharge"] = self.path.rsplit("/", 1)[1]
                    elif "/mode/" in self.path and not mock.ignore_mode:
                        point["mode"] = self.path.rsplit("/", 1)[1]
                    body = b"null"
                self.send_response(200)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                try:
                    self.wfile.write(body)
                except (BrokenPipeError, ConnectionResetError):
                    pass  # Expected when testing the client's request deadline.

        return Handler


@contextlib.contextmanager
def serve(mock):
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), mock.handler())
    thread = threading.Thread(target=server.serve_forever)
    thread.start()
    try:
        yield f"http://127.0.0.1:{server.server_port}"
    finally:
        server.shutdown()
        server.server_close()
        thread.join()


PROBE = None


class ApiTests(unittest.TestCase):
    def setUp(self):
        self.mock = MockEvcc()

    def probe(self, operation="fetch", token="test-token"):
        with serve(self.mock) as url:
            return subprocess.run(
                [PROBE, url, operation], capture_output=True, text=True, timeout=18,
                env={**os.environ, "EVCC_API_KEY": token},
            )

    def test_read_and_slow_confirmation(self):
        result = self.probe("slow")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(json.loads(result.stdout)["mode"], "Slow")
        self.assertEqual([(method, path) for method, path, _ in self.mock.requests], [
            ("GET", "/api/state"),
            ("POST", "/api/loadpoints/1/alwayscharge/on"),
            ("POST", "/api/loadpoints/1/mode/smart"),
            ("GET", "/api/state"),
        ])
        self.assertTrue(all(auth == "Bearer test-token" for _, _, auth in self.mock.requests))

    def test_smart_disables_persistent_charging(self):
        self.mock.state["loadpoints"][0]["alwaysCharge"] = "on"
        result = self.probe("smart")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(self.mock.state["loadpoints"][0]["alwaysCharge"], "off")

    def test_legacy_mode(self):
        point = self.mock.state["loadpoints"][0]
        point.pop("alwaysCharge")
        point["mode"] = "pv"
        result = self.probe("slow")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(point["mode"], "minpv")

    def test_fast(self):
        result = self.probe("fast")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(self.mock.state["loadpoints"][0]["mode"], "now")

    def test_auth_failure_does_not_mutate_or_leak_token(self):
        result = self.probe("slow", "invalid-secret")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("401", result.stderr)
        self.assertNotIn("invalid-secret", result.stderr)
        self.assertFalse(any(method == "POST" for method, _, _ in self.mock.requests))

    def test_partial_failure_is_not_retried_or_confirmed(self):
        self.mock.failure = "/api/loadpoints/1/mode/smart"
        result = self.probe("slow")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("500", result.stderr)
        self.assertEqual(sum(method == "POST" for method, _, _ in self.mock.requests), 2)
        self.assertEqual(self.mock.requests[-1][0], "GET")

    def test_first_step_failure_does_not_issue_second_step(self):
        self.mock.failure = "/api/loadpoints/1/alwayscharge/on"
        result = self.probe("slow")
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(sum(method == "POST" for method, _, _ in self.mock.requests), 1)

    def test_confirmation_mismatch(self):
        self.mock.ignore_mode = True
        result = self.probe("fast")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("did not confirm Fast", result.stderr)

    def test_bad_json(self):
        self.mock.bad_json = True
        result = self.probe()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("Invalid evcc state", result.stderr)

    def test_bounded_request_timeout(self):
        self.mock.delay = 3
        result = self.probe()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("Timeout", result.stderr)


if __name__ == "__main__":
    PROBE = sys.argv.pop(1)
    unittest.main()
