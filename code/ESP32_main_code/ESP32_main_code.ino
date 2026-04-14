#include <WiFi.h>
#include <WebServer.h>
#include <esp_now.h>
#include <ESP32Servo.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <time.h>
#include "soc/soc.h"
#include "soc/rtc_cntl_reg.h"

// ---------- CONFIG: WiFi ----------
const char* WIFI_SSID = "your WIFI name";
const char* WIFI_PASS = "WIFI Pass";

// ---------- OLED setup ----------
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_SDA 21   // ESP32 DevKit V1 SDA
#define OLED_SCL 22   // ESP32 DevKit V1 SCL
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

// ---------- Pins (Updated for ESP32 DevKit V1) ----------
const int irEntry = 27;   // Entry IR sensor (active LOW trigger in logic)
const int irExit  = 26;   // Exit IR sensor

const int slot1   = 32;   // Slot 1 sensor
const int slot2   = 33;   // Slot 2 sensor
const int slot3   = 34;   // Slot 3 sensor (input only)
const int slot4   = 35;   // Slot 4 sensor (input only)

const int servoPin = 13;  // Servo gate
const int redLED   = 25;  // Red indicator LED
const int greenLED = 14;  // Green indicator LED

const int totalSlots = 4;

// ---------- Servo ----------
Servo gateServo;

// ---------- States (preserve original behavior) ----------
bool gateBusy    = false;
bool carEntering = false;
bool carExiting  = false;

bool prevSlot1 = HIGH;
bool prevSlot2 = HIGH;
bool prevSlot3 = HIGH;
bool prevSlot4 = HIGH;

unsigned long lastExitTime = 0;
const unsigned long directionLockDuration = 3000;
volatile int carsExitingCount = 0;

// ---------- Web server ----------
WebServer server(80);

// ---------- Logs ----------
#define LOG_LINES 12
String sysLog[LOG_LINES];
uint8_t sysLogIdx = 0;

void addLog(const String &s) {
  // rotate index and store newest at sysLogIdx, keep ring buffer
  sysLog[sysLogIdx++] = s;
  if (sysLogIdx >= LOG_LINES) sysLogIdx = 0;
  Serial.println("[LOG] " + s);
}

// ---------- Gate control ----------
void gateLock() {
  Serial.println("gateLock()");
  gateServo.write(90);
  digitalWrite(redLED, HIGH);
  digitalWrite(greenLED, LOW);
}

void openGate() {
  Serial.println("openGate()");
  gateServo.write(0);
  digitalWrite(redLED, LOW);
  digitalWrite(greenLED, HIGH);
}

// ---------- Slot count (original - LOW = occupied) ----------
int checkSlots() {
  int count = 0;
  if (digitalRead(slot1) == LOW) count++;
  if (digitalRead(slot2) == LOW) count++;
  if (digitalRead(slot3) == LOW) count++;
  if (digitalRead(slot4) == LOW) count++;
  return count;
}

// ---------- OLED drawing ----------
void drawParkingSlots(int s1, int s2, int s3, int s4) {
  int boxW = 40, boxH = 18;
  int s1x = 5,  s1y = 12;
  int s2x = 70, s2y = 12;
  int s3x = 5,  s3y = 35;
  int s4x = 70, s4y = 35;

  display.drawRect(s1x, s1y, boxW, boxH, SSD1306_WHITE);
  display.drawRect(s2x, s2y, boxW, boxH, SSD1306_WHITE);
  display.drawRect(s3x, s3y, boxW, boxH, SSD1306_WHITE);
  display.drawRect(s4x, s4y, boxW, boxH, SSD1306_WHITE);

  // Fill if occupied (active LOW)
  if (s1 == LOW) display.fillRect(s1x+2, s1y+2, boxW-4, boxH-4, SSD1306_WHITE);
  if (s2 == LOW) display.fillRect(s2x+2, s2y+2, boxW-4, boxH-4, SSD1306_WHITE);
  if (s3 == LOW) display.fillRect(s3x+2, s3y+2, boxW-4, boxH-4, SSD1306_WHITE);
  if (s4 == LOW) display.fillRect(s4x+2, s4y+2, boxW-4, boxH-4, SSD1306_WHITE);

  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  display.setCursor(s1x + 12, s1y + boxH + 2);
  display.print("S1");
  display.setCursor(s2x + 12, s2y + boxH + 2);
  display.print("S2");
  display.setCursor(s3x + 12, s3y + boxH + 2);
  display.print("S3");
  display.setCursor(s4x + 12, s4y + boxH + 2);
  display.print("S4");
}

void updateDisplay(int parkedCars, String msg="") {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0,0);
  display.print("Slots Left: ");
  display.print(totalSlots - parkedCars);
  drawParkingSlots(
    digitalRead(slot1),
    digitalRead(slot2),
    digitalRead(slot3),
    digitalRead(slot4)
  );
  if (msg != "") {
    display.setCursor(0,55);
    display.print(msg);
  }
  display.display();
}

// ---------- NTP (IST) ----------
String getTimestamp() {
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo)) return "--";
  char buf[30];
  strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &timeinfo);
  return String(buf);
}

void initNTP() {
  configTime(19800, 0, "pool.ntp.org", "time.nist.gov"); // IST +5:30
  struct tm timeinfo;
  for (int i = 0; i < 15; i++) {
    if (getLocalTime(&timeinfo)) {
      addLog("Time sync OK");
      return;
    }
    delay(300);
  }
  addLog("Time sync FAILED");
}

// ---------- Plate / history storage ----------
#define HISTORY_SIZE 5
String plateHistory[HISTORY_SIZE];
String timeHistory[HISTORY_SIZE];
int historyIndex = 0;

void addHistory(String plate) {
  plateHistory[historyIndex] = plate;
  timeHistory[historyIndex] = getTimestamp();
  historyIndex = (historyIndex + 1) % HISTORY_SIZE;
}

// ---------- Pending plate saved from CAM (via ESP-NOW) ----------
String pendingPlate = "";
String pendingPlateTime = "";

// ---------- Slot plate/time arrays (index 1..4) ----------
String slotPlate[5];
String slotPlateTime[5];

void setSlotPlate(int slotNum, const String &plate, const String &timeStr) {
  if (slotNum < 1 || slotNum > 4) return;
  slotPlate[slotNum] = plate;
  slotPlateTime[slotNum] = timeStr;
  addLog("Slot " + String(slotNum) + " <- " + plate + " @ " + timeStr);
}
/****************************************************
 * MAIN ESP32 (Parking Controller) - PART 2/3
 * - ESP-NOW receive handler
 * - Assign pending plate when slot becomes LOW (occupied)
 * - Dashboard HTML and /status JSON
 ****************************************************/

// ---------- Plate packet struct used by CAM sender ----------
typedef struct {
  char plate[16];
  char timeStr[20];
} PlatePacket;

// ---------- CAM MAC (confirmed) ----------
uint8_t camMAC[6] = { your ESP-32 cam MAC address };

// ---------- ESP-NOW receive callback ----------
void onDataRecv(const esp_now_recv_info *info, const uint8_t *incomingData, int len) {
  if (len < (int)sizeof(PlatePacket)) {
    addLog("ESP-NOW: bad packet size");
    return;
  }

  PlatePacket p;
  memcpy(&p, incomingData, sizeof(PlatePacket));
  String plate = String(p.plate);
  String camTime = String(p.timeStr);

  String macStr = "";
  if (info) {
    char macStrC[32];
    sprintf(macStrC, "%02X:%02X:%02X:%02X:%02X:%02X",
            info->src_addr[0], info->src_addr[1], info->src_addr[2],
            info->src_addr[3], info->src_addr[4], info->src_addr[5]);
    macStr = String(macStrC);
  }

  addLog("ESP-NOW recv from " + macStr + ": " + plate);

  // Save pending plate (CAM-provided timestamp included if NTP missing)
  pendingPlate = plate;
  // prefer NTP; fallback to camTime later when assigning
  pendingPlateTime = camTime;
}

// ---------- Assign pending plate to slot (real) ----------
void assignPendingToSlot_real(int slotNum) {
  if (pendingPlate.length() == 0) {
    addLog("assignPendingToSlot called but no pending plate");
    return;
  }
  String ts = getTimestamp();
  if (ts == "--" || ts.length() < 3) ts = pendingPlateTime; // fallback
  setSlotPlate(slotNum, pendingPlate, ts);
  // also add to small history ring
  addHistory(pendingPlate);
  pendingPlate = "";
  pendingPlateTime = "";
}

// ---------- Send ENTRY trigger to CAM (ESP-NOW) ----------
typedef struct {
  char msg[8];
} EntryTrigger;

EntryTrigger trigPacket;

void sendEntryTriggerToCam() {
  strcpy(trigPacket.msg, "ENTRY");
  // Ensure peer exists - esp_now_add_peer was called in setup
  esp_err_t result = esp_now_send(camMAC, (uint8_t*)&trigPacket, sizeof(trigPacket));
  if (result == ESP_OK) addLog("Trigger sent to CAM");
  else addLog("Trigger send FAIL: " + String((int)result));
}

// ---------- Dashboard HTML (SaaS style) ----------
const char* HTML_PAGE = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta name="viewport" content="width=device-width, initial-scale=1.0" />
<title>IoT Smart Parking System</title>
<style>
body {margin:0;padding:0;font-family:"Segoe UI",sans-serif;background:#0c0f17;color:white;text-align:center;}
.header {padding:18px;}
h1 {font-size:26px;color:#00eaff;margin:0;}
.card {background:#121826;width:92%;max-width:760px;margin:12px auto;padding:18px;border-radius:12px;box-shadow:0 0 10px #000;border:1px solid rgba(255,255,255,0.06);}
.summary {display:flex;gap:12px;justify-content:center;flex-wrap:wrap;}
.kpi {flex:0 0 180px;background:#0f1720;padding:12px;border-radius:8px;}
.kpi .num{font-size:28px;font-weight:900;color:#9fc5ff;}
.slot-grid {display:grid;grid-template-columns:repeat(2,1fr);gap:12px;margin-top:12px;}
.slot-card {background:#1a2333;padding:12px;border-radius:10px;text-align:left;}
.slot-name{font-weight:800;color:#9fc5ff;}
.occ {color:#ff8a8a;font-weight:800;}
.free {color:#9affc6;font-weight:800;}
.logbox{max-height:200px;overflow:auto;background:#0b0d12;padding:8px;border-radius:6px;text-align:left;font-family:monospace;font-size:13px;color:#dfe8f2;}
.small{font-size:13px;color:#99a1b3}
.table{width:100%;margin-top:8px;border-collapse:collapse}
.table th{color:#9fb6d8;text-align:left;padding:6px}
.table td{padding:6px;border-top:1px solid rgba(255,255,255,0.03)}
</style>
</head>
<body>
<div class="header">
  <h1>Smart Parking System</h1>
  <div class="small">Real-time status • Active-low sensors • ESP-NOW plate assignment</div>
</div>

<div class="card">
  <div class="summary">
    <div class="kpi">
      <div class="small">Available Slots</div>
      <div class="num" id="avail">0</div>
    </div>
    <div class="kpi">
      <div class="small">Occupied Slots</div>
      <div class="num" id="occ">0</div>
    </div>
    <div class="kpi">
      <div class="small">Cars Exiting Count</div>
      <div class="num" id="cex">0</div>
    </div>
  </div>

  <div class="slot-grid" id="slots">
    <div class="slot-card">
      <div class="slot-name">Slot 1</div>
      <div id="s1status">...</div>
      <div id="s1plate" class="small"></div>
    </div>
    <div class="slot-card">
      <div class="slot-name">Slot 2</div>
      <div id="s2status">...</div>
      <div id="s2plate" class="small"></div>
    </div>
    <div class="slot-card">
      <div class="slot-name">Slot 3</div>
      <div id="s3status">...</div>
      <div id="s3plate" class="small"></div>
    </div>
    <div class="slot-card">
      <div class="slot-name">Slot 4</div>
      <div id="s4status">...</div>
      <div id="s4plate" class="small"></div>
    </div>
  </div>

  <div style="margin-top:12px">
    <div class="small">Logs</div>
    <div class="logbox" id="logbox">Loading logs...</div>
  </div>
</div>

<script>
async function updateDashboard() {
  try {
    const r = await fetch('/status');
    const j = await r.json();

    document.getElementById('avail').innerText = j.slots_left;
    document.getElementById('occ').innerText  = 4 - j.slots_left;
    document.getElementById('cex').innerText  = j.carsExitingCount;

    document.getElementById('s1status').innerText = j.slot1 ? 'Occupied' : 'Empty';
    document.getElementById('s1status').className = j.slot1 ? 'occ' : 'free';
    document.getElementById('s1plate').innerText = j.slot1_plate || '';

    document.getElementById('s2status').innerText = j.slot2 ? 'Occupied' : 'Empty';
    document.getElementById('s2status').className = j.slot2 ? 'occ' : 'free';
    document.getElementById('s2plate').innerText = j.slot2_plate || '';

    document.getElementById('s3status').innerText = j.slot3 ? 'Occupied' : 'Empty';
    document.getElementById('s3status').className = j.slot3 ? 'occ' : 'free';
    document.getElementById('s3plate').innerText = j.slot3_plate || '';

    document.getElementById('s4status').innerText = j.slot4 ? 'Occupied' : 'Empty';
    document.getElementById('s4status').className = j.slot4 ? 'occ' : 'free';
    document.getElementById('s4plate').innerText = j.slot4_plate || '';

    const lb = document.getElementById('logbox');
    lb.innerText = (j.log && j.log.length) ? j.log.join('\n') : 'No logs';
  } catch(e){
    console.log('ERR', e);
  }
}

setInterval(updateDashboard, 1500);
updateDashboard();
</script>
</body>
</html>
)rawliteral";

// ---------- Web Handlers ----------
void handleRoot() {
  server.sendHeader("Cache-Control","no-cache, no-store, must-revalidate");
  server.send(200,"text/html",HTML_PAGE);
}

// handleStatus_update defined in Part 3 to include plate/time; route to it in setup.
/****************************************************
 * MAIN ESP32 (Parking Controller) - PART 3/3
 * - Setup: WiFi, NTP, ESP-NOW, server
 * - Loop: original logic preserved; assign pending plate when slot goes LOW
 ****************************************************/

// ---------- status JSON (includes slot plate/time and logs) ----------
void handleStatus_update() {
  int parkedCars = checkSlots();
  bool gateIsOpen = (digitalRead(greenLED)==HIGH);

  String s = "{";
  s += "\"slots_left\":" + String(totalSlots - parkedCars);
  s += ",\"slot1\":" + String(digitalRead(slot1)==LOW?1:0);
  s += ",\"slot2\":" + String(digitalRead(slot2)==LOW?1:0);
  s += ",\"slot3\":" + String(digitalRead(slot3)==LOW?1:0);
  s += ",\"slot4\":" + String(digitalRead(slot4)==LOW?1:0);
  s += ",\"gate_open\":" + String(gateIsOpen?"true":"false");
  s += ",\"carsExitingCount\":" + String(carsExitingCount);

  s += ",\"slot1_plate\":\"" + slotPlate[1] + "\"";
  s += ",\"slot1_time\":\"" + slotPlateTime[1] + "\"";

  s += ",\"slot2_plate\":\"" + slotPlate[2] + "\"";
  s += ",\"slot2_time\":\"" + slotPlateTime[2] + "\"";

  s += ",\"slot3_plate\":\"" + slotPlate[3] + "\"";
  s += ",\"slot3_time\":\"" + slotPlateTime[3] + "\"";

  s += ",\"slot4_plate\":\"" + slotPlate[4] + "\"";
  s += ",\"slot4_time\":\"" + slotPlateTime[4] + "\"";

  s += ",\"log\":[";
  bool first = true;
  // send newest-first
  for(int i=0;i<LOG_LINES;i++){
    int idx = (sysLogIdx + LOG_LINES - 1 - i) % LOG_LINES;
    if (sysLog[idx].length()==0) continue;
    if (!first) s += ",";
    first = false;
    String entry = sysLog[idx];
    entry.replace("\"","'");
    s += "\"" + entry + "\"";
  }
  s += "]";

  s += "}";
  server.send(200,"application/json",s);
}

// ---------- Setup ----------
void setup() {
  WRITE_PERI_REG(RTC_CNTL_BROWN_OUT_REG, 0);
  Serial.begin(115200);
  Wire.begin(OLED_SDA, OLED_SCL);

  if(!display.begin(SSD1306_SWITCHCAPVCC,0x3C)){
    Serial.println("OLED not found!");
    for(;;);
  }

  pinMode(irEntry,INPUT);
  pinMode(irExit,INPUT);

  pinMode(slot1,INPUT);
  pinMode(slot2,INPUT);
  pinMode(slot3,INPUT);
  pinMode(slot4,INPUT);

  pinMode(redLED,OUTPUT);
  pinMode(greenLED,OUTPUT);

  ESP32PWM::allocateTimer(0);
  ESP32PWM::allocateTimer(1);
  ESP32PWM::allocateTimer(2);
  ESP32PWM::allocateTimer(3);

  gateServo.setPeriodHertz(50);
  gateServo.attach(servoPin,500,2400);

  gateLock();
  updateDisplay(checkSlots(),"System Ready");
  addLog("System Ready");

  lastExitTime = millis() - directionLockDuration;

  // WiFi connect
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID,WIFI_PASS);
  addLog("WiFi connecting...");
  unsigned long start=millis();
  while(WiFi.status()!=WL_CONNECTED && millis()-start<15000){
    delay(250);
    Serial.print(".");
  }

  if(WiFi.status()==WL_CONNECTED){
    String ip=WiFi.localIP().toString();
    Serial.println("\nWiFi connected: "+ip);
    addLog("WiFi connected: "+ip);
  } else {
    WiFi.mode(WIFI_AP);
    WiFi.softAP("SmartPark_AP");
    delay(200);
    IPAddress apIP = WiFi.softAPIP();
    Serial.println("AP mode: "+apIP.toString());
    addLog("AP mode: "+apIP.toString());
  }

  // NTP
  initNTP();

  // ---------- ESP-NOW init as RECEIVER ----------
  WiFi.mode(WIFI_STA);
  if (esp_now_init() != ESP_OK) {
    addLog("ESP-NOW init failed");
  } else {
    addLog("ESP-NOW init OK");
  }

  // register receive callback
  esp_now_register_recv_cb(onDataRecv);

  // Add CAM as peer so we can send triggers
  esp_now_peer_info_t peerInfo = {};
  memcpy(peerInfo.peer_addr, camMAC, 6);
  peerInfo.channel = 0;
  peerInfo.encrypt = false;
  if (esp_now_is_peer_exist(camMAC)) {
    addLog("CAM peer already exists");
  } else {
    if (esp_now_add_peer(&peerInfo) != ESP_OK) addLog("Failed to add CAM peer");
    else addLog("CAM peer added");
  }

  // ---------- Web server ----------
  server.on("/", handleRoot);
  server.on("/status", handleStatus_update);
  server.on("/open", [](){ openGate(); addLog("Manual OPEN via web"); server.send(200,"text/plain","Gate opened"); });
  server.on("/close", [](){ gateLock(); addLog("Manual CLOSE via web"); server.send(200,"text/plain","Gate closed"); });

  server.begin();
  addLog("Web server started");
  Serial.println("Web server started");

  // init arrays
  for (int i=1;i<=4;i++) { slotPlate[i] = ""; slotPlateTime[i] = ""; }
  for (int i=0;i<HISTORY_SIZE;i++) { plateHistory[i] = ""; timeHistory[i] = ""; }
  for (int i=0;i<LOG_LINES;i++) { sysLog[i] = ""; }
}

// ---------- Loop (preserve original logic + assign pending plate when slot becomes LOW) ----------
void loop() {
  server.handleClient();

  bool s1 = digitalRead(slot1);
  bool s2 = digitalRead(slot2);
  bool s3 = digitalRead(slot3);
  bool s4 = digitalRead(slot4);

  int sensorEntry = digitalRead(irEntry);
  int sensorExit  = digitalRead(irExit);
  int parkedCars  = checkSlots();

  // Slot 1 changes
  if(s1 != prevSlot1){
    if(s1 == HIGH){
      // Car left
      carsExitingCount++;
      addLog("Car Left S1");
      updateDisplay(parkedCars,"Car Left S1");
      // clear slot plate when car leaves
      slotPlate[1] = "";
      slotPlateTime[1] = "";
    } else {
      // s1 == LOW -> Car parked -> assign pending plate if exists
      addLog("Car Parked S1");
      updateDisplay(parkedCars,"Car Parked S1");
      if (pendingPlate.length() > 0) assignPendingToSlot_real(1);
    }
    prevSlot1 = s1;
    delay(200);
  }

  // Slot 2 changes
  if(s2 != prevSlot2){
    if(s2 == HIGH){
      carsExitingCount++;
      addLog("Car Left S2");
      updateDisplay(parkedCars,"Car Left S2");
      slotPlate[2] = "";
      slotPlateTime[2] = "";
    } else {
      addLog("Car Parked S2");
      updateDisplay(parkedCars,"Car Parked S2");
      if (pendingPlate.length() > 0) assignPendingToSlot_real(2);
    }
    prevSlot2 = s2;
    delay(200);
  }

  // Slot 3 changes
  if(s3 != prevSlot3){
    if(s3 == HIGH){
      carsExitingCount++;
      addLog("Car Left S3");
      updateDisplay(parkedCars,"Car Left S3");
      slotPlate[3] = "";
      slotPlateTime[3] = "";
    } else {
      addLog("Car Parked S3");
      updateDisplay(parkedCars,"Car Parked S3");
      if (pendingPlate.length() > 0) assignPendingToSlot_real(3);
    }
    prevSlot3 = s3;
    delay(200);
  }

  // Slot 4 changes
  if(s4 != prevSlot4){
    if(s4 == HIGH){
      carsExitingCount++;
      addLog("Car Left S4");
      updateDisplay(parkedCars,"Car Left S4");
      slotPlate[4] = "";
      slotPlateTime[4] = "";
    } else {
      addLog("Car Parked S4");
      updateDisplay(parkedCars,"Car Parked S4");
      if (pendingPlate.length() > 0) assignPendingToSlot_real(4);
    }
    prevSlot4 = s4;
    delay(200);
  }

  // Entry logic — preserved, but now we send trigger to CAM before opening gate
  if(sensorEntry==LOW &&
     checkSlots()<totalSlots &&
     !gateBusy &&
     !carExiting &&
     millis()-lastExitTime>=directionLockDuration)
  {
    gateBusy    = true;
    carEntering = true;

    // Trigger CAM to capture plate (ESP-NOW)
    sendEntryTriggerToCam();

    openGate();
    updateDisplay(parkedCars,"Car Entering...");
    addLog("Gate Opened - Car Entering");

    while(digitalRead(irEntry)==LOW);
    delay(200);

    while(digitalRead(irExit)==HIGH);
    while(digitalRead(irExit)==LOW);
    delay(200);

    gateLock();
    addLog("Gate Closed After Entry");
    updateDisplay(checkSlots(),"Entry Complete");

    carEntering = false;
    gateBusy    = false;
    lastExitTime = millis();
  }

  // No slot available
  if(sensorEntry==LOW &&
     checkSlots()>=totalSlots &&
     !gateBusy)
  {
    updateDisplay(parkedCars,"No Slot Available");
    addLog("No Slot Available");
    delay(500);
  }

  // Exit logic
  if(carsExitingCount>0 &&
     sensorExit==LOW &&
     !gateBusy &&
     !carEntering)
  {
    gateBusy  = true;
    carExiting = true;

    openGate();
    updateDisplay(parkedCars,"Cars Exiting...");
    addLog("Gate Opened - Cars Exiting");

    while(carsExitingCount > 0){
      while(digitalRead(irExit) == HIGH) delay(10);
      delay(50);
      while(digitalRead(irExit) == LOW)  delay(10);
      delay(50);
      while(digitalRead(irEntry) == HIGH) delay(10);
      delay(50);
      while(digitalRead(irEntry) == LOW)  delay(10);
      delay(50);

      carsExitingCount--;
      String msg = "One car exited. Remaining: " + String(carsExitingCount);
      addLog(msg);
      updateDisplay(checkSlots(), msg);
      delay(200);
    }

    gateLock();
    addLog("Gate Closed After Exit");
    updateDisplay(checkSlots(),"All Cars Exited");

    carExiting = false;
    gateBusy   = false;
    lastExitTime = millis();
  }

  updateDisplay(checkSlots());
  delay(100);
}
