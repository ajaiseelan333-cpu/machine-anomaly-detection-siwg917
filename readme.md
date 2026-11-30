# Machine Anomaly Detection – SiWG917 Edge Monitor

![Platform](https://img.shields.io/badge/Platform-SiWG917%20(SiWx917)-D91E2A?style=flat-square&logo=silabs&logoColor=white)
![Language](https://img.shields.io/badge/Language-C%20%7C%20JavaScript-00599C?style=flat-square&logo=c&logoColor=white)
![IDE](https://img.shields.io/badge/IDE-Simplicity%20Studio%205-1F6FB2?style=flat-square)
![Dashboard](https://img.shields.io/badge/Dashboard-Node--RED-8F0000?style=flat-square&logo=nodered&logoColor=white)
![License](https://img.shields.io/badge/License-MIT-2EA44F?style=flat-square)
![Status](https://img.shields.io/badge/Status-Tested%20%26%20Working-2EA44F?style=flat-square)

> Real-time machine health monitoring that fuses **vibration, rotation, temperature, humidity, sound and light** from the **built-in sensors of the Silicon Labs SiWG917 Dev Kit**: no external sensor modules. The board streams readings over USB serial, and a Node-RED anomaly engine learns the machine's "normal" and raises **Warning / Alarm** states live on a web dashboard.

---

## 📌 System Overview

**Live dashboard: machine running normally**

![Dashboard – running normally](docs/dashboard_normal.png)

**During the 1-minute calibration**

![Dashboard – calibrating](docs/dashboard_calibrating.png)

```mermaid
flowchart LR
    subgraph Board["SiWG917 Dev Kit"]
        IMU["ICM-40627 IMU<br/>accel + gyro"]
        RHT["Si70xx<br/>temp + humidity"]
        ALS["VEML6035<br/>ambient light"]
        MIC["I2S MEMS mic<br/>sound level (dB)"]
        FW["Firmware<br/>reads every 2 s"]
        IMU --> FW
        RHT --> FW
        ALS --> FW
        MIC --> FW
    end
    FW -- "JSON line @ 115200 baud<br/>USB VCOM" --> NR["Node-RED<br/>anomaly engine"]
    NR -- WebSocket --> DASH["/monitor<br/>Machine health dashboard"]
    NR -- WebSocket --> PHONE["/remote<br/>Phone control page"]
```

1. **Firmware** (this Simplicity Studio project) reads all four on-board sensors every **2 seconds** and prints one JSON line on the board's virtual COM port.
2. **Node-RED** parses each line, spends the first **~1 minute (30 samples)** learning the machine's normal baseline, then compares every new reading against it.
3. The **dashboard** shows each sensor's state (Normal / Warning / Alarm), live values and an event log of every state change.

---

## 🔍 What It Detects

| Sensor (on-board) | Measures | Anomaly rules (default) |
|---|---|---|
| **ICM-40627** 6-axis IMU | Vibration (g), rotation (°/s) | Vibration ≥ 0.10 g → Warning, ≥ 0.30 g → Alarm · Rotation ≥ 20 °/s → Warning, ≥ 60 °/s → Alarm |
| **Si70xx** temp & humidity | Temperature (°C), RH (%) | +5 °C above normal or ≥ 45 °C → Warning · +10 °C or ≥ 55 °C → Alarm · Heating ≥ 1 °C/min → Warning · Humidity ≥ 80 %RH → Warning |
| **MEMS microphone** | Sound level (dB) | +6 dB above normal (≈ 2× louder) → Warning · +12 dB → Alarm |
| **VEML6035** light sensor | Ambient light (lux) | 3× brighter → cover/door open · 3× darker → sensor covered / lamp off |

The IMU is auto-zeroed during calibration, and a noise dead-band (from the calibration spread) stops tiny jitter from being reported as movement.

---

## ✨ Features

- **Self-calibrating:** learns the baseline for each machine, and a **Relearn** button recalibrates at any time
- **Three-level status** per sensor plus an overall machine state
- **Event log:** the last 40 state changes, with timestamps
- **Temperature trend:** rise rate over a 5-minute window catches fast heating early
- **Phone control page** (`/remote`) to switch the machine ON/OFF from a phone
- **Power panel** (V, A, W, PF, Hz, kWh). ⚠️ *Currently simulated and labelled "Simulated" on the dashboard (the PZEM-004T module is offline). Values model the 240 V / 9 W LED bulb used as the test load.*
- All thresholds live in one `CFG` block, so they're easy to tune for a different machine

---

## 📡 Serial Data Format

One line every 2 s (115200 baud):

```json
{"t":29,"h":61,"lux":148,"snd":52.31,"ax":0.01,"ay":-0.02,"az":0.99,"gx":0.42,"gy":-0.18,"gz":0.07}
```

| Key | Meaning | Unit |
|---|---|---|
| `t` | Temperature | °C |
| `h` | Relative humidity | % |
| `lux` | Ambient light (`-1` if unavailable) | lux |
| `snd` | Sound level (omitted if mic not ready) | dB |
| `ax ay az` | Acceleration | g |
| `gx gy gz` | Angular rate | °/s |

Lines starting with `BOOT:` are startup diagnostics and are ignored by Node-RED.

---

## 🗂️ Repository Structure

```
├── app.c / app.h              # App entry hooks
├── icm40627_example.c/.h      # Sensor init + 2 s read loop + JSON output
├── main.c
├── config/                    # Peripheral configs (I2C, SSI, I2S mic, Si70xx, VEML6035, ICM-40627)
├── autogen/                   # Simplicity Studio generated files
├── resources/
├── sl_si91x_icm40627.slcp     # Project definition (components)
└── node-red/
    ├── flows.json             # Anomaly engine + /monitor dashboard + /remote page
    └── package.json           # Required Node-RED nodes
```

---

## 🚀 Getting Started

### Hardware
- Silicon Labs **SiWG917 Dev Kit** (all sensors are on-board)
- USB cable
- A machine to monitor (tested with a 240 V, 9 W LED bulb as the load)

### 1. Flash the firmware
1. Open **Simplicity Studio 5** with **Simplicity SDK 2025.6.3** and **WiSeConnect 3.5.2** installed.
2. **File → Import** this folder as a project.
3. Build, then flash it to the dev kit.
4. Open a serial terminal at **115200 baud**. You should see `BOOT:` lines followed by one JSON line every 2 s.

### 2. Run the Node-RED dashboard
```bash
npm install -g node-red
cd ~/.node-red
npm install node-red-dashboard node-red-node-serialport
node-red
```
1. Open `http://localhost:1880` and go to **Menu → Import**, then select `node-red/flows.json`. Click **Deploy**.
2. Edit the **serial port** node and set your board's COM port (default `COM18`, 115200 baud).
3. Open the dashboard at **`http://localhost:1880/monitor`**.
4. Open **`http://<your-PC-IP>:1880/remote`** on your phone for the control page.

### 3. Calibrate
Keep the machine in its normal running state for **1 minute** after start-up (or after pressing **Relearn**). Monitoring begins automatically.

---

## ⚙️ Tuning

Edit the `CFG` object at the top of the **Machine anomaly engine** function node:

```js
temp: { warnRise: 5, alarmRise: 10, warnAbs: 45, alarmAbs: 55, warnRatePerMin: 1.0 },
vib:  { warn: 0.10, alarm: 0.30 },   // g
rot:  { warn: 20,   alarm: 60 },     // deg/s
snd:  { warnDb: 6,  alarmDb: 12 },   // dB above normal
lux:  { changeRatio: 3.0, minLux: 20 },
```

---

## 🛣️ Roadmap

- [ ] Reconnect a real PZEM-004T for live power data
- [ ] On-device ML anomaly model (SiWG917 AI/ML)
- [ ] Send data over Wi-Fi (MQTT) instead of USB serial
- [ ] Alerts by SMS / Telegram

---

## 👤 Author

**Ajai Seelan R**: ECE, Easwari Engineering College (SRM)
GitHub: [@ajaiseelan333-cpu](https://github.com/ajaiseelan333-cpu)

## 📄 License

Released under the [MIT License](LICENSE). Silicon Labs SDK-generated files keep their original Zlib / MSLA licence headers.
