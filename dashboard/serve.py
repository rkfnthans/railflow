"""Serve RailFlow's local guidance and equipment screens."""

import json
import signal
import time
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlsplit

from camera_feed import CameraFeed, HEAD_ZONES, LIVE_FRAME
from pressure import PressureMonitor, serial_ports

ADDRESS = ("127.0.0.1", 58501)
pressure = PressureMonitor()
camera = CameraFeed()


class GuidanceHandler(SimpleHTTPRequestHandler):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=str(Path(__file__).resolve().parent), **kwargs)

    def do_GET(self):
        url = urlsplit(self.path)
        if url.path == "/":
            self.path = "/index.html" if parse_qs(url.query).get("pressure") == ["live"] else "/home.html"
            super().do_GET()
        elif url.path == "/pressure":
            self.send_json(pressure.snapshot())
        elif url.path == "/serial-ports":
            self.send_json({"ports": serial_ports()})
        elif url.path == "/head-zones":
            self.send_head_zones()
        elif url.path == "/camera-frame.jpg":
            self.send_camera_frame()
        else:
            super().do_GET()

    def do_POST(self):
        if self.headers.get("Origin") != f"http://{ADDRESS[0]}:{ADDRESS[1]}":
            self.send_json({"error": "RailFlow 메인 화면에서 다시 시도해 주세요."}, 403)
            return
        try:
            if self.path == "/camera/start":
                camera.start(self.read_request().get("index"))
                self.send_json(camera.status())
                return
            if self.path == "/camera/stop":
                camera.stop()
                self.send_json(camera.status())
                return
            if self.path == "/pressure/connect":
                port = self.read_request().get("port")
                if port not in serial_ports():
                    raise ValueError("연결된 Uno 포트를 다시 선택해 주세요.")
                pressure.connect(port)
            elif self.path == "/pressure/disconnect":
                pressure.disconnect()
            elif self.path == "/pressure/reset-peaks":
                pressure.reset_peaks()
            elif self.path == "/pressure/calibration":
                request = self.read_request()
                saved = pressure.save_stage(request.get("car"), request.get("stage"))
                self.send_json({**pressure.snapshot(), "saved": saved})
                return
            else:
                self.send_error(404)
                return
        except (OSError, ValueError) as error:
            self.send_json({"error": str(error)}, 400)
            return
        self.send_json(pressure.snapshot())

    def read_request(self):
        size = int(self.headers.get("Content-Length", 0))
        if size < 1 or size > 512:
            raise ValueError("요청 데이터를 확인해 주세요.")
        request = json.loads(self.rfile.read(size))
        if not isinstance(request, dict):
            raise ValueError("요청 데이터를 확인해 주세요.")
        return request

    def send_head_zones(self):
        status = camera.status()
        zones = None
        try:
            # Ignore frames from an earlier run or a stopped camera.
            if time.time() - HEAD_ZONES.stat().st_mtime <= 2.5:
                with HEAD_ZONES.open(encoding="utf-8") as file:
                    zones = json.load(file)
        except (OSError, ValueError):
            pass
        if isinstance(zones, dict) and zones.get("source") == "camera":
            self.send_json({**zones, **status, "fresh": True})
        else:
            self.send_json({**status, "fresh": False})

    def send_camera_frame(self):
        try:
            if time.time() - LIVE_FRAME.stat().st_mtime > 2.5:
                raise FileNotFoundError
            frame = LIVE_FRAME.read_bytes()
        except OSError:
            self.send_response(204)
            self.end_headers()
            return
        self.send_response(200)
        self.send_header("Content-Type", "image/jpeg")
        self.send_header("Content-Length", str(len(frame)))
        self.end_headers()
        try:
            self.wfile.write(frame)
        except (BrokenPipeError, ConnectionResetError):
            pass

    def send_json(self, payload, status=200):
        body = json.dumps(payload).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def end_headers(self):
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def log_message(self, *_):
        pass


def exit_on_terminate(_signum, _frame):
    raise SystemExit


if __name__ == "__main__":
    signal.signal(signal.SIGTERM, exit_on_terminate)
    with ThreadingHTTPServer(ADDRESS, GuidanceHandler) as server:
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass
        finally:
            camera.stop()
            pressure.disconnect()
