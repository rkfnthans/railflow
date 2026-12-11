"use strict";

const levels = { green: "여유", orange: "보통", red: "혼잡" };
const allowedCars = [1, 2, 3];
const cabinModelReference = 15;
const options = new URLSearchParams(location.search);
const requestedCar = Number(options.get("car"));
const selectedCar = window.opener && allowedCars.includes(requestedCar) ? requestedCar : 0;
const channel = "railflow-monitor-demo";
const childWindows = new Map();
const panels = new Map();
let fireCar = 0;
let carLevels = [];
let pressureFresh = false;
let detailCar = selectedCar;
let cameraCars = [];
let cameraStatus = "카메라 위치 데이터 대기 중";

const cars = document.getElementById("monitors");
const reset = document.getElementById("reset");
const notice = document.getElementById("notice");
const template = document.getElementById("monitor-template");
const dataSource = document.getElementById("data-source");

function nearby(car) {
    return allowedCars.filter(other => Math.abs(car - other) === 1);
}

function guidance(car, fire) {
    if (fire === car) {
        const destinations = nearby(car);
        return {
            headline: "즉시 대피해 주세요",
            detail: destinations.length === 2 ? "가까운 연결통로를 이용해 양쪽으로 나뉘어 이동하세요." :
                `${destinations[0]}호차 쪽 연결통로로 이동하세요.`,
            destinations,
            motion: "evacuation",
        };
    }
    if (fire) {
        const away = nearby(car).find(other => Math.abs(other - fire) > Math.abs(car - fire));
        if (Math.abs(car - fire) === 1 && away) {
            return {
                headline: "대피 통로를 비워 주세요",
                detail: `대피 승객이 지나갈 수 있게 ${away}호차 방향으로 이동해 주세요.`,
                destinations: [away],
                motion: "clearance",
            };
        }
        return { headline: "통로를 비워 주세요", detail: "대피하는 승객이 이동할 수 있도록 통로에 서지 말아 주세요.", destinations: [] };
    }
    const level = carLevels[car - 1];
    if (pressureFresh && level === "red") {
        const destination = nearby(car).find(other => carLevels[other - 1] === "green");
        if (destination) {
            return {
                headline: `${destination}호차로 이동해 주세요`,
                detail: "옆 차량에 공간이 있습니다.",
                destinations: [destination],
                motion: "crowding",
            };
        }
    }
    const waiting = pressureFresh ? "압력 기준 설정 대기" : "압력센서 연결 대기";
    return { headline: levels[level] ?? waiting, detail: "", destinations: [] };
}

function drawRoute(element, car, { destinations, motion }) {
    element.hidden = destinations.length === 0;
    if (element.hidden) {
        element.replaceChildren();
        delete element.dataset.motion;
        return;
    }

    element.dataset.motion = motion;
    const diagram = document.createDocumentFragment();
    for (const position of allowedCars) {
        const vehicle = document.createElement("div");
        vehicle.className = "route-car";
        vehicle.textContent = `${position}호차`;
        vehicle.toggleAttribute("data-current", position === car);
        vehicle.toggleAttribute("data-destination", destinations.includes(position));
        vehicle.toggleAttribute("data-incident", position === fireCar);
        diagram.append(vehicle);

        if (position === allowedCars.length) continue;
        const passage = document.createElement("div");
        passage.className = "route-passage";
        const right = position === car && destinations.includes(position + 1);
        const left = position + 1 === car && destinations.includes(position);
        if (right || left) {
            passage.dataset.direction = right ? "right" : "left";
            const arrow = document.createElement("span");
            arrow.className = "route-arrow";
            arrow.textContent = right ? "→" : "←";
            const walker = document.createElement("span");
            walker.className = "route-walker";
            const walkerFollowing = walker.cloneNode();
            passage.append(walker, walkerFollowing, arrow);
        }
        diagram.append(passage);
    }
    element.replaceChildren(diagram);
}

function renderInside(car, panel) {
    const expanded = fireCar === 0 && detailCar === car;
    const count = cameraCars[car - 1];
    panel.selector.disabled = fireCar !== 0;
    panel.selector.setAttribute("aria-expanded", expanded);
    panel.inside.hidden = !expanded;
    panel.message.hidden = expanded && Boolean(count);
    if (!expanded) return;

    panel.insideSource.textContent = cameraStatus;
    panel.cabin.hidden = !count;
    panel.cabinSummary.hidden = !count;
    if (!count) {
        panel.insideHeadline.textContent = "객실 위치 안내 준비 중";
        panel.insideDetail.textContent = "카메라 미리보기에서 1·2·3호차 영역을 지정해 주세요.";
        return;
    }

    const { front, rear } = count;
    const total = front + rear;
    const occupancy = Math.round(total / cabinModelReference * 100);
    panel.front.textContent = `앞쪽 ${front}명`;
    panel.rear.textContent = `뒤쪽 ${rear}명`;
    panel.cabinSummary.textContent = `객실 전체 ${total}명 · 모형 ${cabinModelReference}개 기준 ${occupancy}%`;
    panel.front.toggleAttribute("data-destination", front < rear);
    panel.rear.toggleAttribute("data-destination", rear < front);
    const direction = front > rear ? "right" : front < rear ? "left" : "";
    if (direction) panel.track.dataset.direction = direction;
    else delete panel.track.dataset.direction;
    panel.arrow.textContent = direction === "right" ? "→" : direction === "left" ? "←" : "";

    if (direction) {
        const end = direction === "right" ? "뒤쪽" : "앞쪽";
        panel.insideHeadline.textContent = `${end}이 더 여유롭습니다`;
        panel.insideDetail.textContent = `객실 안에서 이동할 때는 ${end} 공간을 이용해 주세요.`;
    } else if (front === 0) {
        const emptyTrain = cameraCars.every(item => item.front === 0 && item.rear === 0);
        panel.insideHeadline.textContent = emptyTrain ? "세 호차 모두 여유가 있어요" : "이 호차의 앞뒤 모두 여유가 있어요";
        panel.insideDetail.textContent = "카메라에 감지된 모형이 없습니다. 가까운 공간을 이용해 주세요.";
    } else {
        panel.insideHeadline.textContent = "앞뒤 분포가 고릅니다";
        panel.insideDetail.textContent = "가까운 공간을 이용해 주세요.";
    }
}

function render() {
    reset.disabled = selectedCar !== 0 || fireCar === 0;
    for (const [car, panel] of panels) {
        const advice = guidance(car, fireCar);
        const { headline, detail } = advice;
        const level = carLevels[car - 1];
        panel.article.toggleAttribute("data-fire", fireCar === car);
        panel.alert.hidden = fireCar === 0;
        panel.alert.textContent = fireCar ? `${fireCar}호차 화재 · 모의 상황` : "";
        panel.indicator.hidden = fireCar !== 0 || detail === "" || !level;
        panel.indicator.dataset.level = level ?? "";
        panel.indicator.textContent = levels[level] ?? "";
        panel.headline.textContent = headline;
        panel.detail.textContent = detail;
        panel.detail.hidden = detail === "";
        panel.fire.disabled = fireCar !== 0;
        drawRoute(panel.route, car, advice);
        renderInside(car, panel);
    }
}

async function updatePressure() {
    let next = [];
    let fresh = false;
    try {
        const response = await fetch("pressure", { cache: "no-store" });
        if (response.ok) {
            const pressure = await response.json();
            if (pressure.fresh === true && Array.isArray(pressure.levels) && pressure.levels.length === allowedCars.length
                && pressure.levels.every(level => level === null || Object.hasOwn(levels, level))) {
                next = pressure.levels;
                fresh = true;
            }
        }
    } catch {
        // The source status and vehicle panels reflect the connection state below.
    }
    dataSource.textContent = fresh ? "실시간 압력센서 수신 중" : "압력센서 연결 대기";
    if (fresh !== pressureFresh || next.length !== carLevels.length || next.some((level, car) => level !== carLevels[car])) {
        pressureFresh = fresh;
        carLevels = next;
        if (!fireCar) render();
    }
    window.setTimeout(updatePressure, 250);
}

async function updateCamera() {
    let next = [];
    let source = "카메라 위치 데이터 대기 중";
    try {
        const response = await fetch("head-zones", { cache: "no-store" });
        if (response.ok) {
            const snapshot = await response.json();
            if (snapshot.fresh && !snapshot.ready) source = "카메라 연결됨 · 호차 영역 지정 대기";
            if (snapshot.fresh && snapshot.ready && Array.isArray(snapshot.cars) && snapshot.cars.length === allowedCars.length
                && snapshot.cars.every(item => item && [item.front, item.rear].every(value => Number.isSafeInteger(value) && value >= 0))) {
                next = snapshot.cars;
                source = "실시간 카메라 · 감지된 모형";
            }
        }
    } catch {
        // Hide positions when the camera feed is unavailable.
    }
    if (source !== cameraStatus || next.length !== cameraCars.length ||
        next.some(({ front, rear }, i) => front !== cameraCars[i].front || rear !== cameraCars[i].rear)) {
        cameraStatus = source;
        cameraCars = next;
        if (detailCar) renderInside(detailCar, panels.get(detailCar));
    }
    window.setTimeout(updateCamera, 750);
}

function publish(fire) {
    fireCar = fire;
    render();
    for (const [car, target] of childWindows) {
        if (target.closed) childWindows.delete(car);
        else target.postMessage({ channel, type: "state", fireCar }, "*");
    }
}

function openMonitor(car) {
    const url = new URL(location.href);
    url.searchParams.set("car", car);
    const target = window.open(url, `railflow-car-${car}`, "popup,width=840,height=620");
    if (!target) {
        notice.textContent = "이 파일의 팝업을 허용한 뒤 개별 화면을 다시 열어 주세요.";
        return;
    }
    notice.textContent = "";
    childWindows.set(car, target);
    target.focus();
}

function startFire(car) {
    if (fireCar !== 0) return;
    if (selectedCar) window.opener.postMessage({ channel, type: "fire", car }, "*");
    else publish(car);
}

window.addEventListener("message", event => {
    const data = event.data;
    if (!data || data.channel !== channel) return;
    if (selectedCar) {
        if (event.source === window.opener && data.type === "state" && [0, ...allowedCars].includes(data.fireCar)) {
            fireCar = data.fireCar;
            render();
        }
        return;
    }
    if (!allowedCars.includes(data.car) || childWindows.get(data.car) !== event.source) return;
    if (data.type === "ready") event.source.postMessage({ channel, type: "state", fireCar }, "*");
    if (data.type === "fire" && fireCar === 0) publish(data.car);
});

for (const car of selectedCar ? [selectedCar] : allowedCars) {
    const article = template.content.firstElementChild.cloneNode(true);
    const find = name => article.querySelector(`.${name}`);
    const panel = {
        article, message: find("message"), alert: find("alert"), indicator: find("indicator"), headline: find("headline"),
        detail: find("detail"), route: find("route"), fire: find("fire"),
        selector: find("car"), inside: find("inside"), insideSource: find("inside-source"),
        insideHeadline: find("inside-headline"), insideDetail: find("inside-detail"), cabin: find("cabin"),
        front: find("cabin-front"), rear: find("cabin-rear"), track: find("cabin-track"),
        arrow: find("cabin-arrow"), cabinSummary: find("cabin-summary"),
    };
    panel.selector.textContent = `${car}호차`;
    panel.inside.id = `inside-${car}`;
    panel.selector.setAttribute("aria-controls", panel.inside.id);
    panel.selector.addEventListener("click", () => {
        detailCar = detailCar === car ? 0 : car;
        for (const [number, view] of panels) renderInside(number, view);
    });
    panel.fire.setAttribute("aria-label", `${car}호차 모의 화재`);
    panel.fire.addEventListener("click", () => startFire(car));
    const open = find("open");
    open.hidden = selectedCar !== 0;
    open.setAttribute("aria-label", `${car}호차 개별 화면 열기`);
    open.addEventListener("click", () => openMonitor(car));
    panels.set(car, panel);
    cars.append(article);
}

reset.addEventListener("click", () => publish(0));
if (selectedCar) {
    document.body.classList.add("single");
    document.title = `RailFlow ${selectedCar}호차 안내`;
    reset.hidden = true;
    window.opener.postMessage({ channel, type: "ready", car: selectedCar }, "*");
}
render();
updatePressure();
updateCamera();
