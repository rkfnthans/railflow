"use strict";

const screen = document.body.dataset.screen;
const find = id => document.getElementById(id);
const pressureStatus = find("pressure-status");
const cameraStatus = find("camera-status");
const colorNames = { green: "초록", orange: "주황", red: "빨강" };

async function request(path, options) {
    const response = await fetch(path, { cache: "no-store", ...options });
    const data = await response.json();
    if (!response.ok) throw new Error(data.error || "RailFlow 연결을 확인해 주세요.");
    return data;
}

function showStatus(element, message, live) {
    if (element.textContent !== message) element.textContent = message;
    element.toggleAttribute("data-live", live);
}

function showPressureStatus(sample) {
    const message = sample.fresh ? "Uno 연결됨 · RF1 수신 중" :
        sample.port ? "Uno에 연결 중 · RF1 대기" : "Uno 연결 대기";
    showStatus(pressureStatus, message, sample.fresh);
}

function showCamera(snapshot) {
    const ready = snapshot.fresh && snapshot.ready && Array.isArray(snapshot.cars) && snapshot.cars.length === 3;
    const platformReady = ready && Array.isArray(snapshot.platform) && snapshot.platform.length === 3;
    showStatus(cameraStatus, ready ? "실시간 인원 집계 중" :
        snapshot.fresh ? "카메라 연결됨 · 호차 영역 지정 대기" :
        snapshot.camera_running ? "카메라 연결 중" : "카메라 데이터 대기", ready);
    if (screen !== "camera") return;
    document.querySelectorAll("#camera-cards article").forEach((card, car) => {
        const [front, rear, platform] = card.querySelectorAll("dd");
        front.textContent = ready ? `${snapshot.cars[car].front}명` : "–";
        rear.textContent = ready ? `${snapshot.cars[car].rear}명` : "–";
        platform.textContent = platformReady ? `${snapshot.platform[car]}명` : "–";
    });
}

function startPressureScreen() {
    const portSelect = find("port");
    const connect = find("connect");
    const disconnect = find("disconnect");
    const resetPeaks = find("reset-peaks");
    const error = find("equipment-error");
    const frame = find("pressure-frame");
    const cards = [];
    let busy = false;
    let ports = null;
    let sample = {};

    function updateControls() {
        portSelect.disabled = busy || !ports?.length || Boolean(sample.port);
        connect.disabled = portSelect.disabled;
        disconnect.disabled = busy || !sample.port;
        resetPeaks.disabled = busy || !sample.fresh;
        for (const card of cards) {
            for (const button of card.querySelectorAll("button[data-stage]")) {
                button.disabled = busy || !sample.fresh;
            }
        }
    }

    function updateCards(sample) {
        if (!cards.length && sample.channels) {
            sample.channels.forEach((channels, car) => {
                const card = find("sensor-card").content.firstElementChild.cloneNode(true);
                card.querySelector("h2").textContent = `${car + 1}호차`;
                const labels = card.querySelectorAll("dt");
                channels.forEach((channel, sensor) => labels[sensor].textContent = `C${channel} ADC`);
                card.querySelector("fieldset").addEventListener("click", event => {
                    const stage = event.target.closest("button[data-stage]")?.dataset.stage;
                    if (stage) saveStage(card, car + 1, stage);
                });
                cards.push(card);
                find("sensor-cards").append(card);
            });
        }
        cards.forEach((card, car) => {
            const cells = card.querySelectorAll("dd");
            for (let sensor = 0; sensor < 3; ++sensor) {
                cells[sensor].textContent = sample.fresh ? sample.adc[sample.channels[car][sensor]] : "–";
            }
            cells[3].textContent = sample.fresh ? sample.indexes[car] : "–";
            cells[4].textContent = sample.fresh ? (sample.zeroed[car] ?? "–") : "–";
            cells[5].textContent = sample.fresh ? sample.peaks[car] : "–";
            const badge = card.querySelector(".indicator");
            const color = sample.levels?.[car];
            badge.hidden = !sample.fresh;
            badge.dataset.level = color || "";
            badge.textContent = colorNames[color] ? `LED 명령 ${colorNames[color]}` : "기준 설정 대기";
            const points = sample.calibration?.[car];
            if (points) {
                for (const output of card.querySelectorAll("output[data-stage]")) {
                    output.textContent = points[output.dataset.stage] ?? "미저장";
                }
            }
        });
    }

    async function saveStage(card, car, stage) {
        if (busy || !sample.fresh) return;
        busy = true;
        updateControls();
        const feedback = card.querySelector(".calibration-feedback");
        try {
            sample = await request("pressure/calibration", {
                method: "POST", headers: { "Content-Type": "application/json" },
                body: JSON.stringify({ car, stage }),
            });
            updateCards(sample);
            feedback.textContent = `${colorNames[stage]} 기준 ${sample.saved} 저장됨`;
        } catch (failure) {
            feedback.textContent = failure.message;
        } finally {
            feedback.hidden = false;
            busy = false;
            updateControls();
        }
    }

    async function poll() {
        try {
            sample = await request("pressure");
            showPressureStatus(sample);
            if (sample.error) {
                error.textContent = sample.error;
                error.hidden = false;
            } else if (sample.fresh) {
                error.hidden = true;
            }
        } catch {
            sample = {};
            showStatus(pressureStatus, "압력센서 화면 연결 대기", false);
        }
        updateCards(sample);
        frame.hidden = !sample.fresh;
        if (sample.fresh) frame.textContent = `수신한 RF1 프레임 #${sample.sequence}`;
        updateControls();
        setTimeout(poll, 250);
    }

    async function pollPorts() {
        try {
            const devices = await request("serial-ports");
            if (!ports || ports.join() !== devices.ports.join()) {
                const previous = portSelect.value;
                ports = devices.ports;
                const options = ports.length ? ports.map(port => new Option(port, port)) : [new Option("Uno 연결 대기", "")];
                portSelect.replaceChildren(...options);
                if (ports.includes(previous)) portSelect.value = previous;
            }
        } catch {
            ports = null;
            portSelect.replaceChildren(new Option("Uno 포트 검색 대기", ""));
        }
        updateControls();
        setTimeout(pollPorts, 1000);
    }

    async function act(action, body = {}) {
        busy = true;
        connect.disabled = disconnect.disabled = resetPeaks.disabled = true;
        error.hidden = true;
        try {
            await request(`pressure/${action}`, {
                method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(body),
            });
        } catch (failure) {
            error.textContent = failure.message;
            error.hidden = false;
        } finally {
            busy = false;
            updateControls();
        }
    }

    connect.addEventListener("click", () => act("connect", { port: portSelect.value }));
    disconnect.addEventListener("click", () => act("disconnect"));
    resetPeaks.addEventListener("click", () => act("reset-peaks"));
    poll();
    pollPorts();
}

function startCameraScreen() {
    const index = find("camera-index");
    const start = find("camera-start");
    const stop = find("camera-stop");
    const error = find("camera-error");
    const frame = find("camera-frame");
    const waiting = find("camera-frame-wait");
    let snapshot = {};
    let actionError = "";
    let frameUrl;
    let busy = false;

    function updateControls() {
        index.disabled = start.disabled = busy || Boolean(snapshot.camera_running);
        stop.disabled = busy || !snapshot.camera_running;
        const message = actionError || snapshot.camera_error || "";
        if (error.textContent !== message) error.textContent = message;
        error.hidden = !message;
        waiting.textContent = snapshot.camera_running ? "카메라 영상을 기다리는 중입니다." :
            "카메라를 시작하면 영상이 표시됩니다.";
    }

    function showFrame(nextUrl) {
        if (nextUrl) frame.src = nextUrl;
        else frame.removeAttribute("src");
        frame.hidden = !nextUrl;
        waiting.hidden = Boolean(nextUrl);
        if (frameUrl) URL.revokeObjectURL(frameUrl);
        frameUrl = nextUrl;
    }

    async function pollFrame() {
        let nextUrl;
        if (!document.hidden) {
            try {
                const response = await fetch("camera-frame.jpg", {
                    cache: "no-store", signal: AbortSignal.timeout(2000),
                });
                if (response.status === 200) nextUrl = URL.createObjectURL(await response.blob());
            } catch {
                // Try the next frame after a disconnected or slow request.
            }
            showFrame(nextUrl);
        }
        setTimeout(pollFrame, nextUrl ? 125 : 500);
    }

    async function pollCounts() {
        if (!busy) {
            let latest;
            try { latest = await request("head-zones"); }
            catch { latest = {}; }
            if (!busy) {
                snapshot = latest;
                showCamera(snapshot);
                updateControls();
            }
        }
        setTimeout(pollCounts, 400);
    }

    async function act(action, body = {}) {
        busy = true;
        actionError = "";
        updateControls();
        try {
            snapshot = await request(`camera/${action}`, {
                method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(body),
            });
            if (action === "stop") showFrame();
            showCamera(snapshot);
        } catch (failure) {
            actionError = failure.message;
        } finally {
            busy = false;
            updateControls();
        }
    }

    start.addEventListener("click", () => {
        if (index.reportValidity()) act("start", { index: index.valueAsNumber });
    });
    stop.addEventListener("click", () => act("stop"));
    pollCounts();
    pollFrame();
}

async function pollStatus() {
    if (pressureStatus) {
        try { showPressureStatus(await request("pressure")); }
        catch { showPressureStatus({ fresh: false }); }
    }
    if (cameraStatus) {
        try { showCamera(await request("head-zones")); }
        catch { showCamera({ fresh: false }); }
    }
    setTimeout(pollStatus, 1000);
}

if (screen === "pressure") startPressureScreen();
else if (screen === "camera") startCameraScreen();
else pollStatus();
