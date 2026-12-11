"""Run one RailFlow camera preview for the local dashboard."""

import subprocess
import threading

from pressure import ROOT, native_program

HEAD_ZONES = ROOT / "build" / "camera-head-zones.json"
LIVE_FRAME = ROOT / "build" / "camera-live.jpg"
ZONE_LAYOUT = ROOT / "data" / "station-camera-layout.yml"


class CameraFeed:
    def __init__(self):
        self.lock = threading.Lock()
        self.process = None
        self.error = None

    def start(self, index):
        if type(index) is not int or not 0 <= index <= 31:
            raise ValueError("카메라 번호는 0~31 사이여야 합니다.")
        with self.lock:
            if self.process is not None:
                raise ValueError("다른 카메라를 열려면 현재 영상을 먼저 중지해 주세요.")
            program = native_program("railflow_camera_preview")
            LIVE_FRAME.unlink(missing_ok=True)
            process = subprocess.Popen([
                str(program), "--camera", str(index), "--width", "1920", "--height", "1080", "--fps", "30",
                "--detect-heads", "all", "--zone-layout", str(ZONE_LAYOUT.relative_to(ROOT)),
                "--head-zones", str(HEAD_ZONES.relative_to(ROOT)),
                "--live-frame", str(LIVE_FRAME.relative_to(ROOT)), "--no-preview",
            ], cwd=ROOT, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE,
                text=True, encoding="utf-8", errors="replace")
            self.process = process
            self.error = None
            threading.Thread(target=self._watch, args=(process,), daemon=True).start()

    def _watch(self, process):
        error = "카메라 연결이 끊겼습니다. 장치와 카메라 번호를 확인해 주세요."
        with process.stderr as messages:
            for line in messages:
                if line.startswith("Camera preview:"):
                    error = line.split(":", 1)[1].strip()
        process.wait()
        with self.lock:
            if self.process is process:
                self.process = None
                self.error = error

    def stop(self):
        with self.lock:
            process, self.process = self.process, None
            self.error = None
            if process is None:
                return
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=2)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait()
            LIVE_FRAME.unlink(missing_ok=True)
            HEAD_ZONES.unlink(missing_ok=True)

    def status(self):
        with self.lock:
            return {"camera_running": self.process is not None, "camera_error": self.error}
