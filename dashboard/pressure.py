"""Read live RF1 through the RailFlow serial monitor while a port is selected."""

import json
import os
import platform
import re
import subprocess
import tempfile
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CALIBRATION_FILE = ROOT / "data" / "calibration" / "pressure-levels.json"
COLOR_STAGES = ("green", "orange", "red")
LED_CODES = {None: "0", "green": "G", "orange": "A", "red": "R"}
MAX_CAR_SUM = 3 * 1023


def valid_points(points):
    if not isinstance(points, dict) or set(points) - set(COLOR_STAGES):
        return False
    values = [points[stage] for stage in COLOR_STAGES if stage in points]
    return (all(type(value) is int and 0 <= value <= MAX_CAR_SUM for value in values)
            and all(lower < upper for lower, upper in zip(values, values[1:])))


def load_calibration(path, car_count):
    try:
        stored = json.loads(path.read_text(encoding="utf-8"))
    except FileNotFoundError:
        return [{} for _ in range(car_count)]
    if not isinstance(stored, dict) or stored.get("version") != 1:
        raise ValueError("보정 파일의 형식을 확인해 주세요.")
    cars = stored.get("cars")
    if not isinstance(cars, list) or len(cars) != car_count or not all(map(valid_points, cars)):
        raise ValueError("보정 파일의 호차별 기준값을 확인해 주세요.")
    return cars


def write_calibration(path, cars):
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(mode="w", encoding="utf-8", dir=path.parent, delete=False) as file:
            temporary = Path(file.name)
            json.dump({"version": 1, "cars": cars}, file, indent=2)
            file.write("\n")
            file.flush()
            os.fsync(file.fileno())
        temporary.replace(path)
    finally:
        if temporary is not None:
            temporary.unlink(missing_ok=True)


def calibrated_level(total, points):
    if len(points) != len(COLOR_STAGES):
        return None
    if total >= points["red"]:
        return "red"
    if total >= points["orange"]:
        return "orange"
    return "green"


def serial_ports():
    if platform.system() == "Windows":
        import winreg

        try:
            with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r"HARDWARE\DEVICEMAP\SERIALCOMM") as key:
                ports = [winreg.EnumValue(key, i)[1] for i in range(winreg.QueryInfoKey(key)[1])]
        except OSError:
            return []
        return sorted(port for port in ports if isinstance(port, str) and re.fullmatch(r"COM[1-9]\d*", port))
    device_dir = Path("/dev")
    patterns = ("cu.*usb*",) if platform.system() == "Darwin" else ("ttyACM*", "ttyUSB*")
    return sorted({str(port) for pattern in patterns for port in device_dir.glob(pattern) if port.is_char_device()})


def native_program(program):
    system = platform.system()
    native = {"Darwin": "macos", "Windows": "windows", "Linux": "linux"}[system]
    profile = "windows-x64" if system == "Windows" else f"{native}-{platform.machine()}"
    filename = f"{program}.exe" if system == "Windows" else program
    build = ROOT / "build"
    for folder in (build / "native" / profile / "Release", build / "native" / profile, build / "Release", build):
        if (folder / filename).is_file():
            return folder / filename
    raise FileNotFoundError("RailFlow 전체 빌드를 실행한 뒤 다시 연결해 주세요.")


class PressureMonitor:
    def __init__(self, calibration_path=CALIBRATION_FILE):
        firmware = ROOT / "firmware" / "railflow_fsr_uno"
        layout = (firmware / "FsrChannelLayout.hpp").read_text(encoding="utf-8").split("channelsByCar", 1)[1]
        self.channels = [tuple(map(int, row)) for row in re.findall(r"\{(\d+),\s*(\d+),\s*(\d+)\}", layout)]
        if len(self.channels) != 3 or sorted(channel for car in self.channels for channel in car) != list(range(9)):
            raise ValueError("Invalid RailFlow FSR channel order")

        self.calibration_path = calibration_path
        self.calibration_error = None
        try:
            self.calibration = load_calibration(self.calibration_path, len(self.channels))
        except (OSError, ValueError) as error:
            self.calibration = [{} for _ in self.channels]
            self.calibration_error = f"저장한 압력 기준을 불러올 수 없습니다. {error}"
        self.lock = threading.Lock()
        self.process = None
        self.port = None
        self.error = None
        self.sample = None
        self.received_at = 0.0
        self.peaks = [0, 0, 0]

    def connect(self, port):
        with self.lock:
            if self.process is not None:
                raise ValueError("다른 포트에 연결하려면 현재 포트를 먼저 해제해 주세요.")
            process = subprocess.Popen([str(native_program("railflow_serial_monitor")), port, "--raw-rf1", "--led-control"],
                                       stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                       text=True, encoding="utf-8", errors="replace", bufsize=1)
            self.process = process
            self.port = port
            self.error = None
            self.sample = None
            self.received_at = 0.0
            self.peaks = [0, 0, 0]
            threading.Thread(target=self._read, args=(process,), daemon=True).start()

    def _read(self, process):
        displayed, pending = [None] * len(self.channels), [None] * len(self.channels)
        stable = [0] * len(self.channels)
        last_calibration = [None] * len(self.channels)
        error = None
        with process.stdout as output:
            for line in output:
                if line.startswith("Serial monitor:"):
                    error = line.split(":", 1)[1].strip()
                parts = line.strip().split(",")
                if len(parts) != 12 or parts[0] != "RF1" or any(not part.isdecimal() for part in parts[1:]):
                    continue
                sequence, _, *adc = map(int, parts[1:])
                if any(value > 1023 for value in adc):
                    continue
                indexes = [sum(adc[channel] for channel in channels) for channels in self.channels]
                with self.lock:
                    if self.process is not process:
                        break
                    for car, (index, points) in enumerate(zip(indexes, self.calibration)):
                        candidate = calibrated_level(index, points)
                        if points is not last_calibration[car]:
                            displayed[car] = None
                            last_calibration[car] = points
                            stable[car] = 0
                        if candidate != pending[car]:
                            pending[car] = candidate
                            stable[car] = 0
                        stable[car] = min(5, stable[car] + 1)
                        if stable[car] == 5:
                            displayed[car] = candidate
                    self.sample = {"sequence": sequence, "adc": adc, "indexes": indexes, "levels": displayed[:]}
                    self.received_at = time.monotonic()
                    self.peaks = list(map(max, self.peaks, indexes))
                try:
                    process.stdin.write("RFL1," + "".join(LED_CODES[level] for level in displayed) + "\n")
                    process.stdin.flush()
                except (OSError, ValueError):
                    error = "Uno에 LED 명령을 보내지 못했습니다. 연결을 확인해 주세요."
                    break
        try:
            process.stdin.close()
        except OSError:
            pass
        process.wait()
        with self.lock:
            if self.process is process:
                self.process = None
                self.port = None
                self.received_at = 0.0
                self.error = error or "Uno 연결이 끊겼습니다. 포트를 다시 선택해 주세요."

    def disconnect(self):
        with self.lock:
            process, self.process = self.process, None
            if process is not None and process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=1)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait()
            self.port = None
            self.received_at = 0.0
            self.error = None

    def reset_peaks(self):
        with self.lock:
            self.peaks = (self.sample["indexes"] if self.sample else [0, 0, 0])[:]

    def _fresh(self):
        return self.received_at > 0 and time.monotonic() - self.received_at < 1

    def save_stage(self, car, stage):
        if type(car) is not int or not 1 <= car <= len(self.channels) or stage not in COLOR_STAGES:
            raise ValueError("호차와 색상 기준을 확인해 주세요.")
        with self.lock:
            if not self._fresh():
                raise ValueError("우노의 실시간 ADC가 들어올 때 기준을 저장할 수 있습니다.")
            if self.calibration_error:
                raise ValueError(self.calibration_error)
            index = car - 1
            points = {**self.calibration[index], stage: self.sample["indexes"][index]}
            if not valid_points(points):
                raise ValueError("초록(빈 상판), 주황, 빨강 순으로 ADC 합계가 커야 합니다. 현재 하중을 확인해 주세요.")
            next_calibration = self.calibration[:]
            next_calibration[index] = points
            write_calibration(self.calibration_path, next_calibration)
            self.calibration = next_calibration
            self.sample["levels"][index] = None
            return points[stage]

    def snapshot(self):
        with self.lock:
            sample = dict(self.sample or {})
            if sample:
                sample["levels"] = sample["levels"][:]
                sample["zeroed"] = [max(0, total - points["green"]) if "green" in points else None
                                    for total, points in zip(sample["indexes"], self.calibration)]
            return dict(sample, fresh=self._fresh(), channels=self.channels, peaks=self.peaks[:],
                        calibration=[points.copy() for points in self.calibration],
                        port=self.port, error=self.error or self.calibration_error)
