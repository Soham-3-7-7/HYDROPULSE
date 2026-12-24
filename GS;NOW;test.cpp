#include <WiFi.h>
#include <esp_now.h>
#include <WebServer.h>
#include <DHT.h>

#define DHT_PIN       5
#define DHT_TYPE      DHT11

const char* WIFI_SSID = "Airtel_arju_3246";
const char* WIFI_PASS = "Air@01519";

typedef struct __attribute__((packed)) {
  uint8_t  zone_id;
  uint16_t raw_adc;
  uint16_t seq_num;
} SensorPacket;

DHT dht(DHT_PIN, DHT_TYPE);
WebServer server(80);

volatile uint16_t latest_soil_adc = 0;
volatile uint16_t latest_seq      = 0;
volatile unsigned long last_rx_ms = 0;
float latest_temp = 0.0f;
float latest_hum  = 0.0f;

void onDataRecv(const esp_now_recv_info *info, const uint8_t *incomingData, int len) {
  if (len == sizeof(SensorPacket)) {
    SensorPacket pkt;
    memcpy(&pkt, incomingData, sizeof(pkt));
    latest_soil_adc = pkt.raw_adc;
    latest_seq      = pkt.seq_num;
    last_rx_ms      = millis();
  }
}

int calcMoisturePct(uint16_t adc) {
  if (adc == 0) return 0;
  int pct = map((int)adc, 3200, 1400, 0, 100);
  return constrain(pct, 0, 100);
}

// Formats MAC as {0xAA, 0xBB, ...} so you can copy-paste directly!
String getFormattedMacArray() {
  uint8_t mac[6];
  WiFi.macAddress(mac);
  char buf[40];
  snprintf(buf, sizeof(buf), "{0x%02X, 0x%02X, 0x%02X, 0x%02X, 0x%02X, 0x%02X}",
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  return String(buf);
}

const char DASHBOARD_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>JalSetu Ground Station</title>
  <style>
    body { font-family: system-ui, sans-serif; background: #0f172a; color: #f8fafc; margin: 0; padding: 24px; }
    h1 { margin: 0 0 6px; font-size: 1.6rem; }
    .sub { color: #94a3b8; font-size: 0.9rem; margin-bottom: 16px; }
    .info-box { background: #1e293b; border: 1px dashed #38bdf8; border-radius: 10px; padding: 14px 18px; margin-bottom: 20px; max-width: 820px; font-family: monospace; font-size: 0.95rem; color: #7dd3fc; }
    .grid { display: grid; grid-template-columns: repeat(auto-fit, minmax(220px, 1fr)); gap: 16px; max-width: 820px; }
    .card { background: #1e293b; border-radius: 12px; padding: 20px; border: 1px solid #334155; }
    .label { color: #94a3b8; font-size: 0.8rem; text-transform: uppercase; letter-spacing: 0.05em; }
    .val { font-size: 2.3rem; font-weight: 700; margin: 8px 0; color: #38bdf8; }
    .unit { font-size: 1rem; color: #cbd5e1; font-weight: 400; }
    .meta { font-size: 0.85rem; color: #cbd5e1; margin-bottom: 6px; }
    .status { font-size: 0.8rem; color: #4ade80; }
    .offline { color: #f87171; }
  </style>
</head>
<body>
  <h1>JalSetu &mdash; Ground Station Monitor</h1>
  <div class="sub">ESP32-S3 Connected to Wi-Fi &bull; Auto-updates every 2s</div>
  <div class="info-box">
    <div>Paste these 2 lines into your ESP32 DevKit code:</div>
    <div style="margin-top:6px; color:#fff;">#define WIFI_CHANNEL <span id="ch">--</span></div>
    <div style="color:#fff;">uint8_t GS_MAC[] = <span id="mac">--</span>;</div>
  </div>
  <div class="grid">
    <div class="card">
      <div class="label">Soil Moisture (ESP32 DevKit)</div>
      <div class="val"><span id="soilPct">--</span><span class="unit"> %</span></div>
      <div class="meta">Raw ADC: <span id="soilAdc">--</span> | Packet #<span id="seq">--</span></div>
      <div class="status" id="nodeStatus">Waiting for ESP-NOW...</div>
    </div>
    <div class="card">
      <div class="label">Temperature (DHT11)</div>
      <div class="val"><span id="temp">--</span><span class="unit"> &deg;C</span></div>
      <div class="status">Onboard ESP32-S3 (GPIO 5)</div>
    </div>
    <div class="card">
      <div class="label">Humidity (DHT11)</div>
      <div class="val"><span id="hum">--</span><span class="unit"> %</span></div>
      <div class="status">Onboard ESP32-S3 (GPIO 5)</div>
    </div>
  </div>
  <script>
    async function refreshData() {
      try {
        const res = await fetch('/api/data');
        const d = await res.json();
        document.getElementById('ch').textContent      = d.channel;
        document.getElementById('mac').textContent     = d.mac_arr;
        document.getElementById('soilPct').textContent = d.soil_pct;
        document.getElementById('soilAdc').textContent = d.soil_adc;
        document.getElementById('seq').textContent     = d.seq;
        document.getElementById('temp').textContent    = d.temp.toFixed(1);
        document.getElementById('hum').textContent     = d.hum.toFixed(1);
        const st = document.getElementById('nodeStatus');
        if (d.node_online) {
          st.textContent = 'Node Online (Last RX ' + d.age_s + 's ago)';
          st.className = 'status';
        } else {
          st.textContent = 'Node Offline / Waiting...';
          st.className = 'status offline';
        }
      } catch (e) { console.error(e); }
    }
    setInterval(refreshData, 2000);
    refreshData();
  </script>
</body>
</html>
)rawliteral";

void handleRoot() { server.send_P(200, "text/html", DASHBOARD_HTML); }

void handleApiData() {
  unsigned long age_ms = millis() - last_rx_ms;
  bool online = (last_rx_ms > 0) && (age_ms < 10000);
  String json = "{";
  json += "\"channel\":"  + String(WiFi.channel()) + ",";
  json += "\"mac_arr\":\"" + getFormattedMacArray() + "\",";
  json += "\"soil_adc\":" + String(latest_soil_adc) + ",";
  json += "\"soil_pct\":" + String(calcMoisturePct(latest_soil_adc)) + ",";
  json += "\"seq\":"      + String(latest_seq) + ",";
  json += "\"age_s\":"    + String(age_ms / 1000) + ",";
  json += "\"node_online\":" + String(online ? "true" : "false") + ",";
  json += "\"temp\":"     + String(latest_temp, 1) + ",";
  json += "\"hum\":"      + String(latest_hum, 1);
  json += "}";
  server.send(200, "application/json", json);
}

void setup() {
  Serial.begin(115200);
  dht.begin();

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) delay(500);

  esp_now_init();
  esp_now_register_recv_cb(onDataRecv);

  server.on("/", handleRoot);
  server.on("/api/data", handleApiData);
  server.begin();
}

unsigned long last_dht_ms = 0;
void loop() {
  server.handleClient();
  if (millis() - last_dht_ms >= 2000) {
    last_dht_ms = millis();
    float t = dht.readTemperature();
    float h = dht.readHumidity();
    if (!isnan(t) && !isnan(h)) { latest_temp = t; latest_hum = h; }
  }
}
