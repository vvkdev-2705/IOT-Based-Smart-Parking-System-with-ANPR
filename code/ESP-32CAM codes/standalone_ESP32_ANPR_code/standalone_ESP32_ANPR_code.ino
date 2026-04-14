#include <WiFi.h>
#include <WebServer.h>
#include <WiFiClientSecure.h>
#include "esp_camera.h"
#include <time.h>
#include "soc/soc.h"
#include "soc/rtc_cntl_reg.h"

// ---------- WIFI ----------
const char* ssid     = "Your WIFI ID";
const char* password = "WIFI Pass";

// ---------- PlateRecognizer (Cloud) ----------
const char* PR_HOST = "api.platerecognizer.com";
const char* PR_PATH = "/v1/plate-reader/";
const String PR_TOKEN = "paste your token here"; // <- your token

// ---------- General ----------
#define LED_PIN 4
WebServer server(80);

// ---------- Camera pins (AI Thinker) ----------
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

// ---------- Buffers & history ----------
uint8_t *lastImage = NULL;
size_t lastImageLen = 0;

String lastPlate = "--";
String lastPlateTime = "--";

#define HISTORY_SIZE 5
String plateHistory[HISTORY_SIZE];
String timeHistory[HISTORY_SIZE];
int historyIndex = 0;

#define LOG_LINES 10
String logBuffer[LOG_LINES];

void addLog(const String &s) {
  Serial.println("[LOG] " + s);
  // shift down and insert at 0
  for (int i = LOG_LINES - 1; i > 0; --i) logBuffer[i] = logBuffer[i-1];
  logBuffer[0] = s;
}

String getTimestamp() {
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo)) return "--";
  char buf[32];
  strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &timeinfo);
  return String(buf);
}

void addHistory(String plate) {
  plateHistory[historyIndex] = plate;
  timeHistory[historyIndex] = getTimestamp();
  historyIndex = (historyIndex + 1) % HISTORY_SIZE;
}

// tiny json extractor (simple)
String extract(const String& json, const String& key) {
  int pos = json.indexOf(key);
  if (pos < 0) return "";
  pos = json.indexOf(":", pos);
  if (pos < 0) return "";
  pos++;
  while (json[pos] == ' ' || json[pos] == '"' ) pos++;
  int end = pos;
  while (end < json.length() && json[end] != '"' && json[end] != ',' && json[end] != '}') end++;
  return json.substring(pos, end);
}

// --------------------------------------------------
// PlateRecognizer upload: multipart form field = "upload"
// --------------------------------------------------
String sendToPlateRec(uint8_t* data, size_t len, unsigned long timeout_ms = 9000) {
  WiFiClientSecure client;
  client.setInsecure();

  addLog("Connecting to PlateRecognizer...");
  if (!client.connect(PR_HOST, 443)) {
    addLog("PlateRec connect failed");
    return "UNKNOWN";
  }

  String boundary = "ESPBOUNDARY";
  String head = "--" + boundary + "\r\n";
  head += "Content-Disposition: form-data; name=\"upload\"; filename=\"cam.jpg\"\r\n";
  head += "Content-Type: image/jpeg\r\n\r\n";
  String tail = "\r\n--" + boundary + "--\r\n";

  uint32_t total_len = head.length() + len + tail.length();

  // send HTTP request
  client.print(String("POST ") + PR_PATH + " HTTP/1.1\r\n");
  client.print(String("Host: ") + PR_HOST + "\r\n");
  client.print(String("Authorization: ") + PR_TOKEN + "\r\n");
  client.print(String("Content-Type: multipart/form-data; boundary=") + boundary + "\r\n");
  client.print(String("Content-Length: ") + String(total_len) + "\r\n");
  client.print("Connection: close\r\n\r\n");

  client.print(head);
  client.write(data, len);
  client.print(tail);

  // read response
  String response = "";
  unsigned long start = millis();
  while (millis() - start < timeout_ms) {
    while (client.available()) {
      response += (char)client.read();
    }
  }

  addLog("PlateRec response received");
  // PlateRecognizer returns JSON where plate is at results[0].plate
  // naive extraction for "plate":
  String plate = "";
  // try to find "plate":
  int pos = response.indexOf("\"plate\"");
  if (pos >= 0) {
    plate = extract(response, "plate");
  } else {
    // fallback: try number_plate or results array parsing simple
    plate = extract(response, "number_plate");
  }
  if (plate.length() == 0) plate = "UNKNOWN";
  return plate;
}

// --------------------------------------------------
// Capture routine: flush multiple frames, grab latest, save & send
// --------------------------------------------------
String capturePlate() {
  addLog("Capture requested - flushing frames");

  // Flush several frames to ensure freshest frame (3 flush passes)
  for (int i = 0; i < 3; ++i) {
    camera_fb_t* fb = esp_camera_fb_get();
    if (fb) esp_camera_fb_return(fb);
    delay(60);
  }

  // Now capture the real frame
  digitalWrite(LED_PIN, HIGH);
  delay(80); // let LED show
  camera_fb_t* fb = esp_camera_fb_get();
  digitalWrite(LED_PIN, LOW);

  if (!fb) {
    addLog("Capture FAILED");
    return "CAPTURE_FAIL";
  }

  // store image in RAM (replace previous)
  if (lastImage) { free(lastImage); lastImage = NULL; lastImageLen = 0; }
  lastImage = (uint8_t*)malloc(fb->len);
  if (lastImage) {
    memcpy(lastImage, fb->buf, fb->len);
    lastImageLen = fb->len;
  } else {
    addLog("malloc failed — will stream without storing");
  }

  // send to PlateRecognizer (always)
  String plate = sendToPlateRec(fb->buf, fb->len);

  // release frame buffer
  esp_camera_fb_return(fb);

  // update UI memory/state
  lastPlate = plate;
  lastPlateTime = getTimestamp();
  addHistory(plate);

  addLog("Plate: " + plate);
  return plate;
}

const char* DASH_HTML = R"rawliteral(
<!doctype html>
<html>
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Smart Plate Reader</title>
<style>
:root{--bg1:#0b0710;--bg2:#160426;--accent:#8a2be2;--muted:#99a1b3}
html,body{height:100%;margin:0;padding:0;font-family:Arial;background:linear-gradient(180deg,var(--bg1),var(--bg2));color:#eaf0ff}
.wrap{max-width:960px;margin:18px auto;padding:12px}
.row{display:flex;gap:14px}.col{flex:1}
.card{background:rgba(255,255,255,0.03);padding:14px;border-radius:10px;border:1px solid rgba(255,255,255,0.04);box-shadow:0 6px 18px rgba(0,0,0,0.35)}
h1{margin:0;font-size:18px}.small{color:var(--muted);font-size:13px;margin-top:6px}
.plate{font-size:28px;color:var(--accent);font-weight:800;margin-top:8px}
.btn{width:100%;padding:12px;border-radius:10px;border:none;background:linear-gradient(90deg,#8a2be2,#5b21b6);color:white;font-weight:800;cursor:pointer}
.imgbox{height:240px;background:rgba(0,0,0,0.15);display:flex;align-items:center;justify-content:center;border-radius:8px;overflow:hidden}
img#lastimg{max-width:100%;max-height:100%}
table{width:100%;border-collapse:collapse;margin-top:8px}th,td{padding:8px;text-align:left;font-size:14px}th{color:var(--muted);font-size:13px}
tr + tr td{border-top:1px dashed rgba(255,255,255,0.03)}
#log{height:140px;overflow:auto;background:rgba(0,0,0,0.12);padding:8px;border-radius:6px;font-family:monospace;font-size:13px;color:#dfe8f2}
@media(max-width:880px){.row{flex-direction:column}}
</style>
</head>
<body>
<div class="wrap">
  <div class="card" style="display:flex;justify-content:space-between;align-items:center;gap:12px">
    <div><h1>Smart Plate Reader</h1><div class="small">Manual capture • Last 5 plates • IST timestamps</div></div>
    <div style="min-width:220px;text-align:right"><div id="ip" class="small">IP: --</div><div id="status" class="small" style="margin-top:6px">Status: --</div></div>
  </div>

  <div class="row" style="margin-top:12px">
    <div class="col">
      <div class="card">
        <div style="display:flex;justify-content:space-between;align-items:center">
          <div>
            <div class="small">Last Detected Plate</div>
            <div class="plate" id="plate">--</div>
            <div class="small" id="plate_time">--</div>
          </div>
          <div style="width:220px">
            <button id="capBtn" class="btn" onclick="doCapture()">CAPTURE NOW</button>
            <div class="small" style="text-align:center;margin-top:6px">Press to capture and send to OCR</div>
          </div>
        </div>

        <div style="margin-top:12px">
          <div class="small">Last Image</div>
          <div class="imgbox" style="margin-top:8px"><img id="lastimg" src="/last.jpg" alt="last image"></div>
        </div>
      </div>

      <div class="card" style="margin-top:12px">
        <div style="display:flex;justify-content:space-between;align-items:center">
          <div style="font-weight:800">Logs</div>
          <div class="small">Latest on top</div>
        </div>
        <div id="log" style="margin-top:8px">Loading logs...</div>
      </div>
    </div>

    <div style="width:360px">
      <div class="card">
        <div style="font-weight:800">Plate History (Last 5)</div>
        <table><thead><tr><th>Plate</th><th>Time</th></tr></thead><tbody id="history_body"><tr><td colspan="2" class="small">No entries yet</td></tr></tbody></table>
      </div>

      <div class="card" style="margin-top:12px">
        <div style="font-weight:800">Device Info</div>
        <div class="small" style="margin-top:8px">IP: <span id="kv_ip">--</span></div>
        <div class="small">Last Plate: <span id="kv_plate">--</span></div>
        <div class="small">Image Size: <span id="kv_size">0 B</span></div>
      </div>
    </div>
  </div>

  <div style="height:18px"></div>
  <div style="text-align:center;color:var(--muted);font-size:13px">ESP32-CAM • PlateRecognizer</div>
</div>

<script>
async function fetchStatus(){
  try {
    const r = await fetch('/status');
    if (!r.ok) throw 0;
    const j = await r.json();
    document.getElementById('plate').innerText = j.plate || '--';
    document.getElementById('plate_time').innerText = j.time || '--';
    document.getElementById('kv_plate').innerText = j.plate || '--';
    document.getElementById('kv_size').innerText = (j.imgsize || 0) + ' B';
    document.getElementById('ip').innerText = 'IP: ' + (j.ip || location.hostname);
    document.getElementById('kv_ip').innerText = j.ip || location.hostname;
    document.getElementById('status').innerText = 'Status: OK';

    // history
    const hb = document.getElementById('history_body'); hb.innerHTML = '';
    if (j.history && j.history.length) {
      j.history.forEach(entry => {
        const tr = document.createElement('tr');
        const td1 = document.createElement('td'); td1.innerText = entry.plate;
        const td2 = document.createElement('td'); td2.innerText = entry.time;
        tr.appendChild(td1); tr.appendChild(td2);
        hb.appendChild(tr);
      });
    } else {
      hb.innerHTML = '<tr><td colspan="2" class="small">No entries yet</td></tr>';
    }

    // logs
    const logEl = document.getElementById('log');
    logEl.innerText = (j.log && j.log.length) ? j.log.join('\n') : 'No logs';

    // update image (cache-bust)
    const img = document.getElementById('lastimg');
    img.src = '/last.jpg?_=' + Date.now();

  } catch(e) {
    document.getElementById('status').innerText = 'Status: Offline';
  }
}

async function doCapture(){
  const btn = document.getElementById('capBtn');
  btn.disabled = true;
  const old = btn.innerText;
  btn.innerText = 'Capturing...';
  try {
    const r = await fetch('/capture', { method: 'POST' , cache:'no-cache' });
    await r.json();
    setTimeout(()=>{ fetchStatus(); btn.disabled=false; btn.innerText = old; }, 1200);
  } catch(e) {
    btn.disabled = false; btn.innerText = old; alert('Capture failed');
  }
}

setInterval(fetchStatus, 2000);
fetchStatus();
</script>
</body>
</html>
)rawliteral";


void initCamera() {
  camera_config_t config;
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer   = LEDC_TIMER_0;

  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d7 = Y9_GPIO_NUM;

  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;

  config.pin_sscb_sda = SIOD_GPIO_NUM;
  config.pin_sscb_scl = SIOC_GPIO_NUM;

  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;

  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_JPEG;

  // set frame size and buffers
  if (psramFound()) {
    config.frame_size = FRAMESIZE_SVGA; // 800x600
    config.jpeg_quality = 12;
    config.fb_count = 2;
  } else {
    config.frame_size = FRAMESIZE_VGA; // 640x480
    config.jpeg_quality = 14;
    config.fb_count = 1;
  }

  // Ensure latest frame is grabbed
  config.grab_mode = CAMERA_GRAB_LATEST;

  if (esp_camera_init(&config) != ESP_OK) {
    addLog("Camera init fail - restarting");
    delay(2000);
    ESP.restart();
  }
  addLog("Camera ready");
}

void initNTP() {
  configTime(19800, 0, "pool.ntp.org", "time.nist.gov"); // IST +5:30
  struct tm timeinfo;
  for (int i = 0; i < 15; ++i) {
    if (getLocalTime(&timeinfo)) { addLog("Time sync OK"); return; }
    delay(300);
  }
  addLog("Time sync failed");
}

void handleStatus() {
  String json = "{";
  json += "\"ip\":\"" + WiFi.localIP().toString() + "\",";
  json += "\"plate\":\"" + lastPlate + "\",";
  json += "\"time\":\"" + lastPlateTime + "\",";
  json += "\"imgsize\":" + String(lastImageLen) + ",";

  // history
  json += "\"history\":[";
  bool first = true;
  for (int i = 0; i < HISTORY_SIZE; ++i) {
    int idx = (historyIndex + HISTORY_SIZE - 1 - i) % HISTORY_SIZE;
    if (plateHistory[idx].length() == 0) continue;
    if (!first) json += ",";
    first = false;
    json += "{\"plate\":\"" + plateHistory[idx] + "\",\"time\":\"" + timeHistory[idx] + "\"}";
  }
  json += "],";

  // logs
  json += "\"log\":[";
  first = true;
  for (int i = 0; i < LOG_LINES; ++i) {
    if (logBuffer[i].length() == 0) continue;
    if (!first) json += ",";
    first = false;
    String s = logBuffer[i]; s.replace("\"","'");
    json += "\"" + s + "\"";
  }
  json += "]";

  json += "}";
  server.send(200, "application/json", json);
}

void handleLastImage() {
  if (!lastImage || lastImageLen == 0) {
    server.send(404, "text/plain", "No Image");
    return;
  }

  WiFiClient client = server.client();
  client.print("HTTP/1.1 200 OK\r\n");
  client.print("Content-Type: image/jpeg\r\n");
  client.print("Content-Length: " + String(lastImageLen) + "\r\n\r\n");
  client.write(lastImage, lastImageLen);
}

void handleCapture() {
  // Enforce POST only
  if (server.method() != HTTP_POST) {
    server.send(405, "application/json", "{\"err\":\"POST only\"}");
    return;
  }
  capturePlate();
  server.send(200, "application/json", "{\"ok\":true}");
}

void setup() {
  WRITE_PERI_REG(RTC_CNTL_BROWN_OUT_REG, 0);
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT); digitalWrite(LED_PIN, LOW);
  addLog("Booting...");

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) {
    delay(250); Serial.print(".");
  }
  if (WiFi.status() == WL_CONNECTED) addLog("WiFi OK: " + WiFi.localIP().toString());
  else { addLog("WiFi failed - AP mode"); WiFi.mode(WIFI_AP); WiFi.softAP("ESP32CAM_AP"); addLog("AP: " + WiFi.softAPIP().toString()); }

  initNTP();
  initCamera();

  server.on("/", [](){ server.send(200, "text/html", DASH_HTML); });
  server.on("/status", handleStatus);
  server.on("/last.jpg", handleLastImage);
  server.on("/capture", HTTP_POST, handleCapture);

  server.begin();
  addLog("Web server ready");

  // initial capture so dashboard has an image
  capturePlate();
}

void loop() {
  server.handleClient();
}
