# MOSQAI Shield - ESP32-CAM Device Firmware Node

This repository handles the core configuration, flash arrays, and lifecycle loop setups for the hardware-based mosquito tracking container trap node.

## Hardware Specifications & Platform Setup
This codebase is written and compiled explicitly for the **AI-Thinker ESP32-CAM development board** bundled with an OmniVision **OV2640 camera sensor module**.

### Compilation & Flash Configurations:
1. Open this directory inside the **Arduino IDE**.
   Copy `src/mosqai_camera_node/secrets.example.h` to `secrets.h` in the same folder and fill in the Wi-Fi, the backend address, the device id and the device key. `secrets.h` is git-ignored: never put real passwords in the `.ino`.
2. Navigate to `Tools` -> `Board` -> `ESP32 Arduino` and select **ESP32 Wrover Module** (or *AI Thinker ESP32-CAM* depending on your core library installations).
3. Set your internal compilation properties as follows:
   * **Upload Speed:** `115200`
   * **Flash Frequency:** `80MHz`
   * **Flash Mode:** `QIO`
   * **Partition Scheme:** `Huge APP (3MB No OTA/1MB SPIFFS)` — *Required to safely store the heavy JPEG matrix array streaming allocations!*
   * **PSRAM:** `Enabled`

---

## Data Pipeline & Endpoint Communication Structure

The camera talks only to `mosqai-backend`
([contract](https://github.com/MosqAI/mosqai-docs/blob/develop/contracts/camera-http.md)):

1. On boot it joins Wi-Fi and calls `GET /v1/ingest/ping` with its device id and key.
2. About once an hour it takes a VGA (640x480) picture and sends it to
   `POST /v1/ingest/frames` as `multipart/form-data`.
3. The backend asks the AI service, counts what is new, and shows the result to
   the device's owner (mobile app) and the health authority (dashboard).
4. If delivery fails (no network, server error) it tries again after 5 minutes.

---

## Local Verification & Debug Testing Guide

1. Start the AI service (`docker compose up -d` in `mosqai-ai`) and the backend
   (`pnpm start:dev` in `mosqai-backend`).
2. Get a key: `pnpm device:key MSQ-001`, and put it in `secrets.h` with your
   computer's Wi-Fi address as `BACKEND_URL`. Allow port 4000 through the firewall.
3. Flash the board and open the **Serial Monitor** at **`115200 baud`**.
4. Expected output:
   ```
   [BOOT] Backend accepted this device: {"deviceId":"MSQ-001","ai":"up"}
   [SERVER] 201 {"deviceId":"MSQ-001","detected":1,"newMosquitoes":0,"total":0,"captureId":null}
   ```
   A mosquito is counted once the second picture confirms it.
