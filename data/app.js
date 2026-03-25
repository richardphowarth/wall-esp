const state = {
  servos: [],
  selectedId: null,
  hardMinUs: 700,
  hardMaxUs: 2300,
  moveTimer: null,
};

const refs = {
  connectionState: document.getElementById("connectionState"),
  servoCountLabel: document.getElementById("servoCountLabel"),
  servoList: document.getElementById("servoList"),
  selectedServoName: document.getElementById("selectedServoName"),
  selectedServoMeta: document.getElementById("selectedServoMeta"),
  currentUsLabel: document.getElementById("currentUsLabel"),
  pulseSlider: document.getElementById("pulseSlider"),
  invertToggle: document.getElementById("invertToggle"),
  savedMin: document.getElementById("savedMin"),
  savedCenter: document.getElementById("savedCenter"),
  savedMax: document.getElementById("savedMax"),
  savedInvert: document.getElementById("savedInvert"),
  statusMessage: document.getElementById("statusMessage"),
  setMinBtn: document.getElementById("setMinBtn"),
  setCenterBtn: document.getElementById("setCenterBtn"),
  setMaxBtn: document.getElementById("setMaxBtn"),
  centerServoBtn: document.getElementById("centerServoBtn"),
  centerAllBtn: document.getElementById("centerAllBtn"),
  saveBtn: document.getElementById("saveBtn"),
  saveAllBtn: document.getElementById("saveAllBtn"),
  reloadBtn: document.getElementById("reloadBtn"),
  resetBtn: document.getElementById("resetBtn"),
};

function setStatus(message, isError = false) {
  refs.statusMessage.textContent = message;
  refs.statusMessage.style.color = isError ? "#ff8f7a" : "";
}

function setConnection(connected) {
  refs.connectionState.textContent = connected ? "ESP32 Connected" : "Disconnected";
  refs.connectionState.style.color = connected ? "#8ad25c" : "";
}

function getSelectedServo() {
  return state.servos.find((servo) => servo.id === state.selectedId) || null;
}

async function api(path, body) {
  const options = body
    ? {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify(body),
      }
    : {};

  const response = await fetch(path, options);
  const payload = await response.json();
  if (!response.ok || payload.ok === false) {
    throw new Error(payload.error || "Request failed");
  }
  return payload;
}

function renderServoList() {
  refs.servoList.innerHTML = "";
  refs.servoCountLabel.textContent = `${state.servos.length} servos`;

  state.servos.forEach((servo) => {
    const button = document.createElement("button");
    button.className = `servo-item${servo.id === state.selectedId ? " is-selected" : ""}`;
    button.innerHTML = `${servo.name}<span class="servo-id">${servo.id}</span>`;
    button.addEventListener("click", () => {
      state.selectedId = servo.id;
      updateSelectedServo();
      renderServoList();
    });
    refs.servoList.appendChild(button);
  });
}

function updateControlEnabled(enabled) {
  [
    refs.pulseSlider,
    refs.invertToggle,
    refs.setMinBtn,
    refs.setCenterBtn,
    refs.setMaxBtn,
    refs.centerServoBtn,
    refs.saveBtn,
    refs.resetBtn,
  ].forEach((element) => {
    element.disabled = !enabled;
  });
}

function updateSelectedServo() {
  const servo = getSelectedServo();
  updateControlEnabled(Boolean(servo));

  if (!servo) {
    refs.selectedServoName.textContent = "Select a servo";
    refs.selectedServoMeta.textContent = "Channel --";
    refs.currentUsLabel.textContent = "--";
    refs.savedMin.textContent = "--";
    refs.savedCenter.textContent = "--";
    refs.savedMax.textContent = "--";
    refs.savedInvert.textContent = "--";
    return;
  }

  refs.selectedServoName.textContent = servo.name;
  refs.selectedServoMeta.textContent = `Board ${servo.boardIndex} • Channel ${servo.channel}`;
  refs.currentUsLabel.textContent = `${servo.currentUs} us`;
  refs.pulseSlider.min = state.hardMinUs;
  refs.pulseSlider.max = state.hardMaxUs;
  refs.pulseSlider.value = servo.currentUs;
  refs.invertToggle.checked = servo.invert;
  refs.savedMin.textContent = `${servo.minUs} us`;
  refs.savedCenter.textContent = `${servo.centerUs} us`;
  refs.savedMax.textContent = `${servo.maxUs} us`;
  refs.savedInvert.textContent = servo.invert ? "Yes" : "No";
}

function mergeServoUpdate(payload) {
  if (!payload.servos || !payload.servos.length) {
    return;
  }

  payload.servos.forEach((updatedServo) => {
    const index = state.servos.findIndex((servo) => servo.id === updatedServo.id);
    if (index >= 0) {
      state.servos[index] = updatedServo;
    } else {
      state.servos.push(updatedServo);
    }
  });

  if (!state.selectedId && state.servos.length) {
    state.selectedId = state.servos[0].id;
  }

  renderServoList();
  updateSelectedServo();
}

async function refreshServos() {
  try {
    const payload = await api("/api/servos");
    state.servos = payload.servos || [];
    state.hardMinUs = payload.hardMinUs || state.hardMinUs;
    state.hardMaxUs = payload.hardMaxUs || state.hardMaxUs;
    if (!state.selectedId && state.servos.length) {
      state.selectedId = state.servos[0].id;
    }
    renderServoList();
    updateSelectedServo();
    setConnection(true);
    setStatus("Servo data ready.");
  } catch (error) {
    setConnection(false);
    setStatus(error.message, true);
  }
}

function currentSliderValue() {
  return Number(refs.pulseSlider.value);
}

async function postAndMerge(path, body, message) {
  try {
    const payload = await api(path, body);
    mergeServoUpdate(payload);
    setStatus(payload.message || message || "Done");
  } catch (error) {
    setStatus(error.message, true);
  }
}

function queueMove() {
  const servo = getSelectedServo();
  if (!servo) {
    return;
  }

  refs.currentUsLabel.textContent = `${currentSliderValue()} us`;
  clearTimeout(state.moveTimer);
  state.moveTimer = setTimeout(() => {
    postAndMerge("/api/servo/move", { id: servo.id, us: currentSliderValue() }, "Servo moved");
  }, 40);
}

function sendCalibrationUpdate(next) {
  postAndMerge("/api/servo/setCalibration", next, "Calibration updated");
}

function applyCalibration(part) {
  const servo = getSelectedServo();
  if (!servo) {
    return;
  }

  sendCalibrationUpdate({
    id: servo.id,
    minUs: part === "min" ? currentSliderValue() : servo.minUs,
    centerUs: part === "center" ? currentSliderValue() : servo.centerUs,
    maxUs: part === "max" ? currentSliderValue() : servo.maxUs,
    invert: refs.invertToggle.checked,
  });
}

function wireEvents() {
  document.querySelectorAll(".nav-tab").forEach((button) => {
    button.addEventListener("click", () => {
      document.querySelectorAll(".nav-tab").forEach((tab) => tab.classList.remove("is-active"));
      document.querySelectorAll(".view").forEach((view) => view.classList.remove("is-active"));
      button.classList.add("is-active");
      document.querySelector(`[data-view-panel="${button.dataset.view}"]`).classList.add("is-active");
    });
  });

  refs.pulseSlider.addEventListener("input", queueMove);
  refs.invertToggle.addEventListener("change", () => {
    const servo = getSelectedServo();
    if (!servo) {
      return;
    }

    sendCalibrationUpdate({
      id: servo.id,
      minUs: servo.minUs,
      centerUs: servo.centerUs,
      maxUs: servo.maxUs,
      invert: refs.invertToggle.checked,
    });
  });
  refs.setMinBtn.addEventListener("click", () => applyCalibration("min"));
  refs.setCenterBtn.addEventListener("click", () => applyCalibration("center"));
  refs.setMaxBtn.addEventListener("click", () => applyCalibration("max"));
  refs.centerServoBtn.addEventListener("click", () => {
    const servo = getSelectedServo();
    if (servo) {
      postAndMerge("/api/servo/center", { id: servo.id }, "Servo centered");
    }
  });
  refs.centerAllBtn.addEventListener("click", () => {
    postAndMerge("/api/servo/centerAll", {}, "All servos centered");
  });
  refs.saveBtn.addEventListener("click", () => {
    const servo = getSelectedServo();
    if (servo) {
      postAndMerge("/api/servo/save", { id: servo.id }, "Calibration saved");
    }
  });
  refs.saveAllBtn.addEventListener("click", () => {
    postAndMerge("/api/servo/saveAll", {}, "All calibrations saved");
  });
  refs.reloadBtn.addEventListener("click", async () => {
    try {
      const payload = await api("/api/servo/reload", {});
      state.servos = payload.servos || [];
      renderServoList();
      updateSelectedServo();
      setStatus("Calibrations reloaded from storage.");
    } catch (error) {
      setStatus(error.message, true);
    }
  });
  refs.resetBtn.addEventListener("click", () => {
    const servo = getSelectedServo();
    if (servo) {
      postAndMerge("/api/servo/reset", { id: servo.id }, "Calibration reset");
    }
  });
}

wireEvents();
refreshServos();
