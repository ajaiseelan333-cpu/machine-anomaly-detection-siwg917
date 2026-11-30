# Machine Anomaly Detection – SiWG917

Detects abnormal machine behaviour using only the **built-in sensors of the Silicon Labs SiWG917 (SiWx917) dev kit** and shows it live on a **Node-RED dashboard**.

| Sensor | What it watches |
|---|---|
| ICM-40627 IMU | Vibration (accel) and shaking/rotation (gyro) |
| Si70xx | Temperature, heating rate, humidity |
| Microphone | Sound level change (dB above normal) |
| Light sensor | Ambient light change |

## How it works
1. Firmware (this Simplicity Studio project) reads all sensors and prints one JSON line every 2 s over the board's VCOM serial port (115200 baud).
2. Node-RED reads the serial port, learns the machine's "normal" for ~1 minute, then flags **Warning / Alarm** when readings drift away from normal.
3. Dashboard pages: `/ui`, `/monitor`, `/remote`. A "relearn" button recalibrates.

## Folders
- `app.c`, `icm40627_example.c`, `config/`, `autogen/` – SiWG917 firmware (Simplicity Studio 5, SiSDK 2025.6.3, WiseConnect 3.5.2)
- `node-red/flows.json` – Node-RED anomaly engine + dashboard

## Run it
1. Open the project in Simplicity Studio 5, build and flash to the SiWG917 dev kit.
2. Install Node-RED, then in your Node-RED folder:
   `npm install node-red-dashboard node-red-node-serialport`
3. Node-RED → Menu → Import → select `node-red/flows.json` → Deploy.
4. Change the serial port node to your board's COM port (default `COM18`).
5. Open `http://localhost:1880/ui`.

Thresholds (temperature, vibration, sound, light) are in the `CFG` block at the top of the function node.

> Power panel values are simulated (PZEM-004T module offline) and marked "Simulated" on the dashboard.
