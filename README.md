# **WALL-E ESP32 Control Project**

A modular **ESP32-based control system** for a WALL-E-style robot using:

- **Xbox-compatible Bluetooth controller**
- **Bluepad32** on the controller node
- **ESP-NOW wireless peer-to-peer**
- **Separate Controller, Head, and Arm nodes**
- **Packet sequencing + timeout failsafe**
- **Servo-ready motion mapping** with placeholder hardware output

This project is set up for early integration and motion testing before wiring in the final head, eye, and arm servo hardware.

---

## **1. Project Structure**

```text
wall-e/
│
├─ platformio.ini           # PlatformIO environments for each ESP32
├─ include/
│   ├─ shared.h             # Shared packet structs, enums, protocol definitions
│   └─ README
├─ src/
│   ├─ config_template.h    # MAC address template
│   ├─ config.h             # Local MAC config (gitignored)
│   ├─ controller/main.cpp  # Controller ESP32 (TX)
│   ├─ head/main.cpp        # Head node ESP32 (RX)
│   └─ arms/main.cpp        # Arm node ESP32 (RX)
├─ lib/
│   └─ README
├─ test/
│   └─ README
└─ README.md
```

---

## **2. Requirements**

### **Hardware**

- 3 x **ESP32 dev boards**
- 1 x **Bluetooth gamepad** supported by Bluepad32
- USB cables for programming
- Optional head/arm servos and PWM driver hardware for later integration

### **Software**

- **VS Code** with **PlatformIO**
- **ESP32 Platform** installed via PlatformIO
- **Bluepad32-compatible Arduino framework package** from `platformio.ini`

---

## **3. Project Roles**

### **Controller Node**

- Connects to a Bluetooth gamepad through **Bluepad32**
- Reads joystick and button input
- Sends **HeadCommand** and **ArmCommand** packets over **ESP-NOW**
- Toggles between `MODE_MANUAL` and `MODE_MANUAL_ASSIST` with the **RB / R1** button

### **Head Node**

- Receives head command packets from the controller
- Maps joystick input to:
  - **head yaw**
  - **head pitch**
  - **eye tilt**
- Smooths motion using speed-limited interpolation
- Falls back to a safe neutral pose if packets stop arriving

### **Arm Node**

- Receives arm command packets from the controller
- Maps joystick input to:
  - **left arm**
  - **right arm**
  - **arm bias**
- Smooths motion using speed-limited interpolation
- Falls back to a safe neutral pose if packets stop arriving

At the moment, both receiver nodes keep their onboard LED on while commands are fresh, and the actual servo write functions are placeholders for later PCA9685 or direct-servo integration.

---

## **4. Setup Instructions**

1. **Clone the project**

```bash
git clone https://github.com/yourusername/wall-e.git
cd wall-e
```

2. **Open the folder in VS Code with PlatformIO**

3. **Check `platformio.ini`**

- Board: `esp32dev`
- Framework: `arduino`
- Serial speed: `115200`
- Environments:
  - `controller`
  - `head_node`
  - `arm_node`

4. **Install dependencies**

PlatformIO will pull the required framework package automatically when you build.

---

## **5. Configure MAC Addresses**

The controller node needs the MAC address of both receiver ESP32 boards.

1. Flash this sketch to the **Head** and **Arm** ESP32 boards one at a time:

```cpp
#include <WiFi.h>

void setup() {
  Serial.begin(115200);
  WiFi.mode(WIFI_STA);
  Serial.println(WiFi.macAddress());
}

void loop() {}
```

2. Copy the printed MAC addresses into a local config file:

```bash
cp src/config_template.h src/config.h
```

3. Replace the placeholder values in `src/config.h`:

```cpp
const uint8_t HEAD_NODE_MAC[] = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF};
const uint8_t ARM_NODE_MAC[]  = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66};
```

4. Do not commit `src/config.h`. It is already ignored in `.gitignore`.

---

## **6. Flashing the Nodes**

- **Controller Node** -> `src/controller/main.cpp`
- **Head Node** -> `src/head/main.cpp`
- **Arm Node** -> `src/arms/main.cpp`

Use PlatformIO **Build**, **Upload**, and **Monitor** for each board.

The default serial ports in `platformio.ini` are:

- `controller` -> `/dev/cu.usbserial-10`
- `head_node` -> `/dev/cu.usbserial-11`
- `arm_node` -> `/dev/cu.usbserial-12`

Adjust those values if your system assigns different device names.

---

## **7. Control Mapping**

Current controller behavior from `src/controller/main.cpp`:

- **Left stick X** -> head yaw
- **Left stick Y** -> head pitch
- **Right stick X** -> eye tilt and arm bias
- **Right stick Y** -> both arm lifts
- **R1 / RB** -> toggle between `MODE_MANUAL` and `MODE_MANUAL_ASSIST`
- **A / B / X / Y / LB / RB / View / Menu** -> packed into button flags for future behaviors

Input values pass through a small deadzone before being transmitted.

---

## **8. Runtime Behavior**

### **Controller Node**

- Onboard LED turns on when the gamepad connects
- Sends head and arm packets every **20 ms**
- Prints periodic stats:
  - uptime
  - packets sent
  - free heap
  - active mode

### **Head Node**

- Validates packet version, type, sender, and sequence number
- Rejects stale or malformed packets
- Maps input to target angles:
  - yaw: `-45` to `45` degrees
  - pitch: `-20` to `20` degrees
  - eyes: `-20` to `20` degrees
- Uses a **500 ms timeout** to return to a safe neutral pose
- Keeps LED on only while commands are fresh

### **Arm Node**

- Validates packet version, type, sender, and sequence number
- Rejects stale or malformed packets
- Maps input to target angles:
  - left arm: `-10` to `90` degrees
  - right arm: `-10` to `90` degrees
  - arm bias: `-20` to `20` degrees
- Supports future motion flags such as:
  - return home
  - hold pose
  - mirror arms
- Uses a **500 ms timeout** to return to a safe neutral pose
- Keeps LED on only while commands are fresh

---

## **9. Protocol Notes**

Shared protocol definitions live in `include/shared.h`.

The project currently defines:

- Node IDs for controller, head, and arms
- Packet types for:
  - heartbeat
  - head command
  - arm command
  - animation trigger
  - status
  - e-stop
- Control modes:
  - `MODE_SAFE`
  - `MODE_MANUAL`
  - `MODE_MANUAL_ASSIST`
  - `MODE_ANIMATION`
  - `MODE_IDLE`

Not all packet types are fully used yet, but the protocol is already structured for future expansion.

---

## **10. PlatformIO CLI Commands**

### **Build**

```bash
pio run -e controller
pio run -e head_node
pio run -e arm_node
```

### **Upload**

```bash
pio run -t upload -e controller
pio run -t upload -e head_node
pio run -t upload -e arm_node
```

### **Monitor Serial Output**

```bash
pio device monitor -e controller
pio device monitor -e head_node
pio device monitor -e arm_node
```

### **Build, Upload, and Monitor**

```bash
pio run -t upload -e controller
pio device monitor -e controller
```

### **Clean**

```bash
pio run -t clean -e controller
pio run -t clean -e head_node
pio run -t clean -e arm_node
```

---

## **11. Current Limitations**

- `writeHeadServos()` and `writeArmServos()` are still placeholders
- Animation triggers are defined but not yet implemented
- Status and heartbeat packet flows are defined in the protocol but not fully wired up
- `src/config_template.h` still contains an outdated comment header and can be renamed or cleaned up later

---

## **12. Next Steps**

1. Wire real servo outputs for head, eyes, and arms
2. Add calibrated angle-to-PWM conversion
3. Implement animation trigger handling on head and arm nodes
4. Add node-to-controller status reporting
5. Add explicit emergency stop and home-position routines

---

## **13. Troubleshooting**

- **Controller does not connect** -> confirm your gamepad is supported by Bluepad32 and Bluetooth pairing is working
- **Receiver LED never turns on** -> verify MAC addresses in `src/config.h`
- **Nodes keep returning to center** -> packets are timing out after 500 ms; check ESP-NOW communication
- **Packets are rejected** -> make sure all boards are running the same protocol definitions from `include/shared.h`
- **No movement even with valid packets** -> current code computes target angles, but actual servo output is not implemented yet
