#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_now.h>
#include <WiFiClientSecure.h>
#include "esp_camera.h"
#include <time.h>
#include "soc/soc.h"
#include "soc/rtc_cntl_reg.h"

// ------------ WiFi for PlateRecognizer -------------
const char* ssid     = "wifi id";
const char* password = "wifi password";

// ------------ PlateRecognizer API -------------
const char* PR_HOST = "api.platerecognizer.com";
const char* PR_PATH = "/v1/plate-reader/";
const String PR_TOKEN = "Your Token";

// ------------ ESP-NOW Receiver (MAIN ESP MAC) -------------
uint8_t MAIN_MAC[] = { your ESP 32 board MAC address };

// ------------ Flash LED -------------
#define LED_PIN 4

// ------------ Data struct sent over ESP-NOW -------------
typedef struct {
  char plate[16];
  char timeStr[20];
} PlatePacket;

PlatePacket packet;

// ------------ Log Helper -------------
void printLog(String s) {
  Serial.println("[CAM] " + s);
}

// ------------ Camera Pins (AI Thinker Board) -------------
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

// --------------------------------------------------
// Time Helper
// -------------------------------------------------- 
String getTimestamp() {
  struct tm t;
  if (!getLocalTime(&t)) return "--";
  char buf[20];
  strftime(buf, sizeof(buf), "%H:%M:%S", &t);
  return String(buf);
}

// --------------------------------------------------
// Upload to PlateRecognizer API
// --------------------------------------------------
String sendToPlateRec(uint8_t* img, size_t len) {
  WiFiClientSecure client;
  client.setInsecure();

  if (!client.connect(PR_HOST, 443)) {
    printLog("PlateRec connect failed");
    return "UNKNOWN";
  }

  String boundary = "BOUND123";
  String head = "--" + boundary + "\r\n";
  head += "Content-Disposition: form-data; name=\"upload\"; filename=\"cam.jpg\"\r\n";
  head += "Content-Type: image/jpeg\r\n\r\n";
  String tail = "\r\n--" + boundary + "--\r\n";

  uint32_t totalLen = head.length() + len + tail.length();

  client.printf("POST %s HTTP/1.1\r\n", PR_PATH);
  client.printf("Host: %s\r\n", PR_HOST);
  client.printf("Authorization: %s\r\n", PR_TOKEN.c_str());
  client.printf("Content-Type: multipart/form-data; boundary=%s\r\n", boundary.c_str());
  client.printf("Content-Length: %u\r\n\r\n", totalLen);

  client.print(head);
  client.write(img, len);
  client.print(tail);

  String resp = "";
  unsigned long start = millis();
  while (millis() - start < 9000)
    while (client.available())
      resp += (char)client.read();

  int p = resp.indexOf("\"plate\"");
  if (p < 0) return "UNKNOWN";

  int q = resp.indexOf(":", p);
  int s = resp.indexOf("\"", q + 1);
  int e = resp.indexOf("\"", s + 1);

  return resp.substring(s + 1, e);
}
// --------------------------------------------------
// ESP-NOW SEND CALLBACK (Updated for IDF v5)
// --------------------------------------------------
void OnDataSent(const wifi_tx_info_t *info, esp_now_send_status_t status) {
  if (info) {
    char macStr[20];
    sprintf(macStr,
            "%02X:%02X:%02X:%02X:%02X:%02X",
            info->des_addr[0], info->des_addr[1], info->des_addr[2],
            info->des_addr[3], info->des_addr[4], info->des_addr[5]);

    Serial.printf("[CAM] Sent to: %s | Status: %s\n",
                  macStr,
                  status == ESP_NOW_SEND_SUCCESS ? "OK" : "FAIL");
  } else {
    Serial.printf("[CAM] Send status: %s\n",
                  status == ESP_NOW_SEND_SUCCESS ? "OK" : "FAIL");
  }
}

// --------------------------------------------------
// Capture + PlateRecognizer + ESP-NOW Send
// --------------------------------------------------
void captureAndSend() {
  printLog("Capturing...");

  // Flush old frames
  for (int i = 0; i < 3; i++) {
    camera_fb_t* fb = esp_camera_fb_get();
    if (fb) esp_camera_fb_return(fb);
    delay(60);
  }

  digitalWrite(LED_PIN, HIGH);
  delay(120);

  camera_fb_t* fb = esp_camera_fb_get();
  digitalWrite(LED_PIN, LOW);

  if (!fb) {
    printLog("Capture FAILED");
    return;
  }

  String plate = sendToPlateRec(fb->buf, fb->len);
  esp_camera_fb_return(fb);

  String timeStr = getTimestamp();

  strncpy(packet.plate, plate.c_str(), sizeof(packet.plate));
  strncpy(packet.timeStr, timeStr.c_str(), sizeof(packet.timeStr));

  esp_now_send(MAIN_MAC, (uint8_t*)&packet, sizeof(packet));

  printLog("Plate Sent: " + plate);
}

// --------------------------------------------------
// Camera Initialization
// --------------------------------------------------
void initCamera() {
  camera_config_t c;
  c.ledc_channel = LEDC_CHANNEL_0;
  c.ledc_timer   = LEDC_TIMER_0;

  c.pin_d0 = Y2_GPIO_NUM;  c.pin_d1 = Y3_GPIO_NUM;
  c.pin_d2 = Y4_GPIO_NUM;  c.pin_d3 = Y5_GPIO_NUM;
  c.pin_d4 = Y6_GPIO_NUM;  c.pin_d5 = Y7_GPIO_NUM;
  c.pin_d6 = Y8_GPIO_NUM;  c.pin_d7 = Y9_GPIO_NUM;

  c.pin_xclk = XCLK_GPIO_NUM;
  c.pin_pclk = PCLK_GPIO_NUM;
  c.pin_vsync = VSYNC_GPIO_NUM;
  c.pin_href = HREF_GPIO_NUM;

  c.pin_sscb_sda = SIOD_GPIO_NUM;
  c.pin_sscb_scl = SIOC_GPIO_NUM;

  c.pin_pwdn  = PWDN_GPIO_NUM;
  c.pin_reset = RESET_GPIO_NUM;

  c.xclk_freq_hz = 20000000;
  c.pixel_format = PIXFORMAT_JPEG;
  c.frame_size = FRAMESIZE_VGA;
  c.jpeg_quality = 12;
  c.fb_count = 1;
  c.grab_mode = CAMERA_GRAB_LATEST;

  esp_camera_init(&c);
  printLog("Camera Ready");
}
// --------------------------------------------------
// SETUP
// --------------------------------------------------
void setup() {
  WRITE_PERI_REG(RTC_CNTL_BROWN_OUT_REG, 0);  
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);

  printLog("Booting...");

  // -------- WiFi for PlateRecognizer --------
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) delay(100);

  printLog("WiFi OK: " + WiFi.localIP().toString());

  // -------- Time Sync --------
  configTime(19800, 0, "pool.ntp.org", "time.nist.gov");
  delay(1000);

  // -------- Camera --------
  initCamera();

  // -------- ESP-NOW Init --------
  WiFi.mode(WIFI_STA);
  esp_now_init();
  esp_now_register_send_cb(OnDataSent);

  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, MAIN_MAC, 6);
  peer.channel = 0;
  peer.encrypt = false;
  esp_now_add_peer(&peer);

  printLog("ESP-NOW Ready");
}

// --------------------------------------------------
// LOOP
// --------------------------------------------------
void loop() {
  captureAndSend();
  delay(3000);   // capture every 3 seconds
}