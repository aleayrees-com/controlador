"""Regression checks for pairing and phone-to-plugin command delivery."""

from __future__ import annotations

import http.client
import json
import socket
import threading
import time
import unittest

from remote_bridge import BridgeState, PluginServer
from remote_http import PhoneServer, valid_command


class RemoteProtocolTests(unittest.TestCase):
    """Exercise the local bridge without audio or a physical phone."""

    def test_pairing_limits_wrong_guesses(self) -> None:
        bridge = BridgeState()
        for attempt in range(5):
            self.assertIsNone(bridge.pair("phone", "wrong"), attempt)
        self.assertIsNone(bridge.pair("phone", bridge.pin))
        self.assertEqual(bridge.token, bridge.pair("another-phone", bridge.pin))

    def test_command_validation_rejects_out_of_range_slot(self) -> None:
        self.assertTrue(valid_command({"cmd": "drum", "slot": 11}))
        self.assertFalse(valid_command({"cmd": "drum", "slot": 12}))
        self.assertFalse(valid_command({"cmd": "gain", "slot": 4, "value": 0.5}))
        self.assertFalse(valid_command({"cmd": "gain", "slot": 1, "value": float("nan")}))

    def test_phone_command_reaches_plugin_socket(self) -> None:
        bridge = BridgeState()
        plugin = PluginServer(("127.0.0.1", 0), bridge)
        threading.Thread(target=plugin.serve_forever, daemon=True).start()
        sample = socket.create_connection(plugin.server_address)
        sample.settimeout(2)
        sample.sendall(b'{"tone":0,"armed":false}\n')
        for _ in range(50):
            if bridge.snapshot()["connected"]:
                break
            time.sleep(0.01)
        self.assertTrue(bridge.command({"cmd": "drum", "slot": 3}))
        self.assertEqual(json.loads(sample.recv(1024)), {"cmd": "drum", "slot": 3})
        sample.close()
        plugin.shutdown()
        plugin.server_close()

    def test_http_rejects_commands_without_pairing(self) -> None:
        bridge = BridgeState()
        server = PhoneServer(bridge, ("127.0.0.1", 0))
        threading.Thread(target=server.serve_forever, daemon=True).start()
        client = http.client.HTTPConnection("127.0.0.1", server.server_port)
        client.request("POST", "/command", '{"cmd":"stop"}', {"Content-Type": "application/json"})
        response = client.getresponse()
        self.assertEqual(response.status, 400)
        response.read()
        client.request("POST", "/pair", json.dumps({"pin": bridge.pin}), {"Content-Type": "application/json"})
        self.assertEqual(json.loads(client.getresponse().read())["token"], bridge.token)
        client.close()
        server.shutdown()
        server.server_close()

    def test_phone_assets_are_served(self) -> None:
        server = PhoneServer(BridgeState(), ("127.0.0.1", 0))
        threading.Thread(target=server.serve_forever, daemon=True).start()
        client = http.client.HTTPConnection("127.0.0.1", server.server_port)
        for path in ("/", "/phone.css", "/phone.js"):
            client.request("GET", path)
            response = client.getresponse()
            self.assertEqual(response.status, 200, path)
            self.assertGreater(len(response.read()), 100, path)
        client.close()
        server.shutdown()
        server.server_close()


if __name__ == "__main__":
    unittest.main()
