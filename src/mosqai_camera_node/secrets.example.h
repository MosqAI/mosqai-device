// Copy to secrets.h (same folder, git-ignored) and fill in per device.
// Never commit secrets.h.
#pragma once

#define WIFI_SSID        "your-wifi"
#define WIFI_PASSWORD    "your-wifi-password"

// mosqai-backend base URL, no trailing slash and no /v1: http://<laptop-ip>:4000
// locally (not "localhost"), or the hosted https:// address.
#define BACKEND_URL      "http://192.168.1.10:4000"

// Shown when the device is registered (dashboard: Devices -> Add device, or
// `pnpm device:key MSQ-001` in mosqai-backend). The key is shown only once.
#define DEVICE_ID        "MSQ-001"
#define DEVICE_KEY       "mqk_paste-the-key-here"

// Optional: time between pictures in milliseconds (default one hour).
// #define FRAME_INTERVAL_MS 3600000UL
