"""PC-only HTTP fixtures for Pi4 / ESP32 M3-M4. Use on a trusted test LAN."""

import argparse
import hashlib
import ipaddress
import json
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

SLOT_BYTES = 0x180000
TARGET = "A.2"
CHUNK_BYTES = 4096
SCHEMA_CASES = ("F4a", "F4b", "F4c", "F4d", "F4e", "F4f")
CASES = ("F1", "F2", "F3", "F4", *SCHEMA_CASES, "F5", "F6", "F7", "F8", "F9", "F10")


def invalidate_schema(case, manifest):
    if case == "F4a":
        del manifest["project"]
    elif case == "F4b":
        manifest["size"] = str(manifest["size"])
    elif case == "F4c":
        manifest["size"] = 0
    elif case == "F4d":
        manifest["sha256"] = manifest["sha256"][:-1]
    elif case == "F4e":
        manifest["image_url"] = ""
    elif case == "F4f":
        manifest["image_url"] = manifest["image_url"].replace("http://", "https://", 1)


def read_image(path, role, *, different_version=False):
    """Check ESP32 app descriptor metadata, not full image validity or authenticity."""
    if path is None:
        return None
    with path.open("rb") as stream:
        data = stream.read(SLOT_BYTES + 1)
    if not 112 <= len(data) <= SLOT_BYTES:
        raise ValueError(f"{path}: invalid image size {len(data)}")
    # ESP32 app descriptor follows the 24-byte header and 8-byte segment header.
    if data[0] != 0xE9 or data[32:36] != bytes.fromhex("32 54 cd ab"):
        raise ValueError(f"{path}: expected an ESP application binary")
    version = data[48:80].partition(b"\0")[0].decode("ascii")
    project = data[80:112].partition(b"\0")[0].decode("ascii")
    version_ok = version != TARGET if different_version else version == TARGET
    if project != f"uwb_swap_{role}" or not version or not version_ok:
        raise ValueError(f"{path}: unexpected project/version: {project} {version}")
    return data


def build_routes(base_url, anchor=None, tag=None, wrong_version=None):
    routes = {}
    for case in CASES:
        manifest_path = f"/{case}/manifest.json"
        image_path = f"/{case}/firmware.bin"
        if case == "F3":
            continue  # Deliberately absent manifest.
        if case == "F4":
            routes[manifest_path] = (200, "application/json", b'{"role":')
            continue
        image = anchor
        if case in SCHEMA_CASES:
            # Schema rejection precedes image access, even without --anchor.
            image = anchor or bytes(CHUNK_BYTES)
        elif case == "F7":
            image = bytes(CHUNK_BYTES)
        elif case == "F8":
            image = tag
        elif case == "F9":
            image = wrong_version
        if image is None:
            routes[manifest_path] = (503, "text/plain", b"Fixture image not supplied")
            continue
        digest = hashlib.sha256(image).hexdigest()
        if case == "F2":
            digest = ("1" if digest[0] == "0" else "0") + digest[1:]
        manifest = {
            "project": "UWB-DW3000",
            "role": "anchor",
            "version": "A.3" if case == "F10" else TARGET,
            "size": SLOT_BYTES + 1 if case == "F5" else len(image),
            "sha256": digest,
            "image_url": base_url + image_path,
        }
        if case in SCHEMA_CASES:
            invalidate_schema(case, manifest)
        elif case != "F6":
            routes[image_path] = (200, "application/octet-stream", image)
        routes[manifest_path] = (200, "application/json", json.dumps(manifest).encode())
    return routes


class OtaServer(ThreadingHTTPServer):
    manifest_delay = 0
    stall_after = 0
    stall_seconds = 0
    rate_kib = 0


class OtaHandler(BaseHTTPRequestHandler):
    def do_HEAD(self):
        self.serve_route(False)

    def do_GET(self):
        self.serve_route(True)

    def serve_route(self, send_body):
        status, mime, body = self.server.routes.get(self.path, (404, "text/plain", b"Not found"))
        try:
            if send_body and status == 200 and self.server.manifest_delay and self.path in (
                "/F1/manifest.json", "/F10/manifest.json"
            ):
                self.log_message("Delaying %s headers by %s s", self.path, self.server.manifest_delay)
                time.sleep(self.server.manifest_delay)
            self.send_response(status)
            self.send_header("Content-Type", mime)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            if send_body:
                if mime == "application/octet-stream":
                    self.send_image(body)
                else:
                    self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError, ConnectionAbortedError):
            self.log_message("Client disconnected: %s", self.path)

    def send_image(self, body):
        stall_at = self.server.stall_after if self.path == "/F1/firmware.bin" else 0
        offset = 0
        while offset < len(body):
            end = min(offset + CHUNK_BYTES, len(body))
            if offset < stall_at < end:
                end = stall_at
            self.wfile.write(body[offset:end])
            if end == stall_at:
                self.wfile.flush()
                self.log_message("F1 stall after %d bytes for %s s", end, self.server.stall_seconds)
                time.sleep(self.server.stall_seconds)
            elif self.server.rate_kib and end < len(body):
                time.sleep((end - offset) / (1024 * self.server.rate_kib))
            offset = end


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bind", type=ipaddress.IPv4Address, default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8000)
    parser.add_argument("--anchor", type=Path, help="Anchor A.2 for F1/F2/F5/F6/F10")
    parser.add_argument("--tag", type=Path, help="Tag A.2 for F8")
    parser.add_argument("--wrong-version", type=Path, help="Anchor other than A.2 for F9")
    parser.add_argument("--rate-kib", type=int, default=0, help="KiB/s per download; 0 = unlimited")
    parser.add_argument("--manifest-delay", type=int, default=0, help="F1/F10 GET header delay in seconds")
    parser.add_argument("--stall-after", type=int, help="Pause F1 GET after this many image bytes")
    parser.add_argument("--stall-seconds", type=int, help="F1 pause duration in seconds")
    args = parser.parse_args()
    if args.bind.is_unspecified or not 1 <= args.port <= 65535 or min(args.rate_kib, args.manifest_delay) < 0:
        parser.error("Use a concrete IPv4 address, port 1..65535 and nonnegative rate/delay")
    if (args.stall_after is None) != (args.stall_seconds is None):
        parser.error("Specify --stall-after and --stall-seconds together")
    base = f"http://{args.bind}:{args.port}"
    try:
        anchor = read_image(args.anchor, "anchor")
        if args.stall_after is not None:
            if not anchor or not 0 < args.stall_after < len(anchor) or args.stall_seconds <= 0:
                parser.error("Stall requires --anchor, an offset inside the image and positive seconds")
        routes = build_routes(base, anchor,
                              read_image(args.tag, "tag"),
                              read_image(args.wrong_version, "anchor", different_version=True))
        server = OtaServer((str(args.bind), args.port), OtaHandler)
    except (OSError, ValueError) as error:
        parser.error(str(error))
    with server:
        server.routes = routes
        server.rate_kib = args.rate_kib
        server.manifest_delay = args.manifest_delay
        server.stall_after = args.stall_after or 0
        server.stall_seconds = args.stall_seconds or 0
        print("Test HTTP only. Restart after changing binaries. Ctrl+C to stop.")
        for case in CASES:
            path = f"/{case}/manifest.json"
            status = routes[path][0] if path in routes else 404
            print(f"{base}{path}  HTTP {status}")
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
