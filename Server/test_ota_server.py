import hashlib
import json
import threading
import unittest
from http.client import HTTPConnection
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch

from ota_server import OtaHandler, OtaServer, SLOT_BYTES, build_routes, main, read_image


class ServerTest(unittest.TestCase):
    def test_descriptor_guard(self):
        with TemporaryDirectory() as directory:
            path = Path(directory) / "app.bin"
            data = bytearray(112)
            data[0] = 0xE9
            data[32:36] = bytes.fromhex("32 54 cd ab")
            data[48:51] = b"A.1"
            data[80:95] = b"uwb_swap_anchor"
            path.write_bytes(data)
            with self.assertRaises(ValueError):
                read_image(path, "anchor")
            self.assertEqual(read_image(path, "anchor", different_version=True), data)
            data[48:51] = b"A.2"
            path.write_bytes(data)
            self.assertEqual(read_image(path, "anchor"), data)
            with self.assertRaises(ValueError):
                read_image(path, "tag")

    def start_server(self):
        server = OtaServer(("127.0.0.1", 0), OtaHandler)
        self.addCleanup(server.server_close)
        base = f"http://127.0.0.1:{server.server_port}"
        server.routes = build_routes(base)
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        self.addCleanup(thread.join)
        self.addCleanup(server.shutdown)
        return server, base

    def test_invalid_options(self):
        for options in (["--stall-after", "1"], ["--stall-seconds", "1"],
                        ["--manifest-delay", "-1"], ["--stall-after", "1", "--stall-seconds", "2"]):
            with self.subTest(options=options), patch("sys.argv", ["ota_server.py", *options]):
                with self.assertRaises(SystemExit) as error:
                    main()
                self.assertEqual(error.exception.code, 2)

    def test_f1_stall_boundary(self):
        server, base = self.start_server()
        image = bytes(range(256)) * 40
        server.routes = build_routes(base, image)
        server.stall_after = 4101
        server.stall_seconds = 190
        paused = threading.Event()
        resume = threading.Event()

        def pause(seconds):
            paused.set()
            resume.wait(3)

        client = HTTPConnection(*server.server_address, timeout=3)
        self.addCleanup(client.close)
        with patch("ota_server.time.sleep", side_effect=pause) as sleep:
            client.request("GET", "/F1/firmware.bin")
            response = client.getresponse()
            try:
                self.assertTrue(paused.wait(2))
                prefix = response.read(4101)
                self.assertEqual(prefix, image[:4101])
            finally:
                resume.set()
            self.assertEqual(prefix + response.read(), image)
            sleep.assert_called_once_with(190)

    def test_http_cases(self):
        server, base = self.start_server()

        def request(path, method="GET", expected=200):
            client = HTTPConnection(*server.server_address, timeout=3)
            try:
                client.request(method, path)
                response = client.getresponse()
                self.assertEqual(response.status, expected)
                body = response.read()
                if method == "HEAD":
                    self.assertEqual(body, b"")
                    return int(response.getheader("Content-Length"))
                self.assertEqual(len(body), int(response.getheader("Content-Length")))
                return body
            finally:
                client.close()

        request("/F1/manifest.json", expected=503)
        request("/F10/manifest.json", expected=503)
        for suffix in "abcdef":
            request(f"/F4{suffix}/manifest.json")
        request("/../.git/config", expected=404)
        anchor = b"fixture" * 2000
        server.routes = build_routes(base, anchor, b"tag", b"old")
        request("/F3/manifest.json", expected=404)
        with self.assertRaises(json.JSONDecodeError):
            json.loads(request("/F4/manifest.json"))
        digest = hashlib.sha256(anchor).hexdigest()
        for suffix in "abcdef":
            with self.subTest(case="F4" + suffix):
                url = f"{base}/F4{suffix}/firmware.bin"
                expected = {
                    "project": "UWB-DW3000", "role": "anchor", "version": "A.2",
                    "size": len(anchor), "sha256": digest, "image_url": url,
                }
                if suffix == "a":
                    del expected["project"]
                else:
                    expected.update({
                        "b": {"size": str(len(anchor))},
                        "c": {"size": 0},
                        "d": {"sha256": digest[:63]},
                        "e": {"image_url": ""},
                        "f": {"image_url": "https://" + url[7:]},
                    }[suffix])
                self.assertEqual(json.loads(request(f"/F4{suffix}/manifest.json")), expected)
                request(f"/F4{suffix}/firmware.bin", expected=404)
        server.manifest_delay = 20
        for case in ("F1", "F2", "F5", "F6", "F7", "F8", "F9", "F10"):
            with self.subTest(case=case):
                path = f"/{case}/manifest.json"
                with patch("ota_server.time.sleep") as sleep:
                    raw = request(path)
                    self.assertEqual(request(path, "HEAD"), len(raw))
                    if case in ("F1", "F10"):
                        sleep.assert_called_once_with(20)
                    else:
                        sleep.assert_not_called()
                manifest = json.loads(raw)
                self.assertEqual(manifest["project"], "UWB-DW3000")
                self.assertRegex(manifest["sha256"], r"^[0-9a-f]{64}$")
                self.assertIs(type(manifest["size"]), int)
                version = "A.3" if case == "F10" else "A.2"
                self.assertEqual((manifest["role"], manifest["version"]), ("anchor", version))
                image_path = f"/{case}/firmware.bin"
                self.assertEqual(manifest["image_url"], base + image_path)
                if case == "F6":
                    self.assertEqual((manifest["size"], manifest["sha256"]), (len(anchor), digest))
                    request(image_path, expected=404)
                    continue
                image = request(image_path)
                self.assertEqual(request(image_path, "HEAD"), len(image))
                self.assertEqual(image, {"F7": bytes(4096), "F8": b"tag", "F9": b"old"}.get(case, anchor))
                self.assertEqual(manifest["size"], SLOT_BYTES + 1 if case == "F5" else len(image))
                self.assertEqual(manifest["sha256"] == hashlib.sha256(image).hexdigest(), case != "F2")
