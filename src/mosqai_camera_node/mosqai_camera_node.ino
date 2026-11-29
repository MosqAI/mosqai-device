#include "esp_camera.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>

// Wi-Fi, backend address, device id and device key live in secrets.h, which git
// ignores. Copy secrets.example.h to secrets.h and fill it in.
// Contract: mosqai-docs/contracts/camera-http.md
#include "secrets.h"

#ifndef FRAME_INTERVAL_MS
#define FRAME_INTERVAL_MS 3600000UL   // one picture an hour
#endif
#define RETRY_INTERVAL_MS 300000UL    // sooner again if it could not be delivered

// The camera only talks to mosqai-backend, which asks the AI service and records
// the result for this device's owner and the health authority.
const String frameUrl = String(BACKEND_URL) + "/v1/ingest/frames";
const String pingUrl = String(BACKEND_URL) + "/v1/ingest/ping";

// Plain client for a local http:// server, TLS client for a hosted https:// one.
WiFiClient plainClient;
WiFiClientSecure tlsClient;

void beginRequest(HTTPClient &http, const String &url) {
  if (url.startsWith("https://")) {
    // Encrypted, but the server certificate is not checked yet (no CA bundle on the board).
    tlsClient.setInsecure();
    http.begin(tlsClient, url);
  } else {
    http.begin(plainClient, url);
  }
  http.addHeader("X-Device-Id", DEVICE_ID);
  http.addHeader("X-Device-Key", DEVICE_KEY);
}

bool connectWiFi() {
  if (WiFi.status() == WL_CONNECTED) return true;
  WiFi.disconnect();
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to Wi-Fi");
  for (int i = 0; i < 60 && WiFi.status() != WL_CONNECTED; i++) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  return WiFi.status() == WL_CONNECTED;
}

#define PWDN_GPIO_NUM     32
#define RESET_GPIO_NUM    -1
#define XCLK_GPIO_NUM      0
#define SIOD_GPIO_NUM     26
#define SIOC_GPIO_NUM     27
#define Y9_GPIO_NUM       35
#define Y8_GPIO_NUM       34
#define Y7_GPIO_NUM       39
#define Y6_GPIO_NUM       36
#define Y5_GPIO_NUM       21
#define Y4_GPIO_NUM       19
#define Y3_GPIO_NUM       18
#define Y2_GPIO_NUM        5
#define VSYNC_GPIO_NUM    25
#define HREF_GPIO_NUM     23
#define PCLK_GPIO_NUM     22

void setup() {
  Serial.begin(115200);
  Serial.setDebugOutput(true);
  Serial.println();

  // ─── CAMERA INITIALIZATION SECTOR ───
  camera_config_t config;
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_sscb_sda = SIOD_GPIO_NUM;
  config.pin_sscb_scl = SIOC_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_JPEG;

  config.frame_size = FRAMESIZE_VGA; 
  config.jpeg_quality = 10;         
  config.fb_count = 1;

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("Camera initialization failed with error 0x%x\n", err);
    delay(10000);
    ESP.restart();
  }

  if (connectWiFi()) pingBackend();
}

void loop() {
  bool delivered = captureAndTransmitFrame();
  unsigned long wait = delivered ? FRAME_INTERVAL_MS : RETRY_INTERVAL_MS;
  Serial.printf("Next picture in %lu s\n", wait / 1000);
  delay(wait);
}

void pingBackend() {
  HTTPClient http;
  beginRequest(http, pingUrl);
  http.setTimeout(60000);
  int httpCode = http.GET();
  if (httpCode == 200) {
    Serial.println("[BOOT] Backend accepted this device: " + http.getString());
  } else if (httpCode == 401) {
    Serial.println("[BOOT] Rejected: check DEVICE_ID and DEVICE_KEY in secrets.h");
  } else {
    Serial.printf("[BOOT] Backend not reachable, HTTP code %d\n", httpCode);
  }
  http.end();
}

// Returns false when the picture should be retried soon.
bool captureAndTransmitFrame() {
  if (!connectWiFi()) {
    Serial.println("[ERROR] No Wi-Fi, skipping this picture.");
    return false;
  }

  // The driver keeps one frame buffered, taken right after the previous send.
  // Throw it away so the picture shows the trap as it is now.
  camera_fb_t *stale = esp_camera_fb_get();
  if (stale) esp_camera_fb_return(stale);

  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) {
    Serial.println("[ERROR] Camera capture failed.");
    return false;
  }

  HTTPClient http;
  beginRequest(http, frameUrl);
  // Image analysis (and a sleeping free-plan server) can take a while.
  http.setTimeout(60000);

  String boundary = "----MosqAiBoundaryGrid777";
  http.addHeader("Content-Type", "multipart/form-data; boundary=" + boundary);

  String head = "--" + boundary + "\r\n";
  head += "Content-Disposition: form-data; name=\"file\"; filename=\"capture.jpg\"\r\n";
  head += "Content-Type: image/jpeg\r\n\r\n";

  String tail = "\r\n--" + boundary + "--\r\n";
  size_t totalLength = head.length() + fb->len + tail.length();

  uint8_t *buffer = (uint8_t *)malloc(totalLength);
  if (!buffer) {
    Serial.println("[ERROR] Not enough memory to build the upload.");
    esp_camera_fb_return(fb);
    http.end();
    return false;
  }

  memcpy(buffer, head.c_str(), head.length());
  memcpy(buffer + head.length(), fb->buf, fb->len);
  memcpy(buffer + head.length() + fb->len, tail.c_str(), tail.length());
  esp_camera_fb_return(fb);

  Serial.println("Sending picture...");
  int httpCode = http.POST(buffer, totalLength);
  if (httpCode > 0) {
    Serial.printf("[SERVER] %d %s\n", httpCode, http.getString().c_str());
  } else {
    Serial.printf("[ERROR] Connection failed: %s\n", http.errorToString(httpCode).c_str());
  }

  free(buffer);
  http.end();
  // Retry soon only when trying again can help.
  return !(httpCode <= 0 || httpCode == 429 || httpCode >= 500);
}
