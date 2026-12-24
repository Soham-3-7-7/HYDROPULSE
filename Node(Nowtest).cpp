#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>

// ================= CONFIG (MATCHES YOUR ESP32-S3) =================
#define WIFI_CHANNEL  9
uint8_t GS_MAC[] = {0xDC, 0xB4, 0xD9, 0x16, 0x0D, 0xBC};

#define ZONE_ID       1
#define SOIL_ADC_PIN  34
// ==================================================================

typedef struct __attribute__((packed)) {
  uint8_t  zone_id;
  uint16_t raw_adc;
  uint16_t seq_num;
} SensorPacket;

uint16_t seq_counter = 0;

void setup() {
  Serial.begin(115200);
  WiFi.mode(WIFI_STA);

  // Force DevKit onto Channel 9 to match your Airtel router & ESP32-S3
  esp_wifi_set_promiscuous(true);
  esp_wifi_set_channel(WIFI_CHANNEL, WIFI_SECOND_CHAN_NONE);
  esp_wifi_set_promiscuous(false);

  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW Init Failed!");
    return;
  }

  esp_now_peer_info_t peerInfo = {};
  memcpy(peerInfo.peer_addr, GS_MAC, 6);
  peerInfo.channel = WIFI_CHANNEL;
  peerInfo.encrypt = false;
  esp_now_add_peer(&peerInfo);

  Serial.println("ESP32 DevKit Sensor Node Ready!");
}

void loop() {
  uint16_t adc = analogRead(SOIL_ADC_PIN);
  SensorPacket pkt = {ZONE_ID, adc, ++seq_counter};

  esp_err_t res = esp_now_send(GS_MAC, (uint8_t *)&pkt, sizeof(pkt));
  Serial.printf("Sent Zone %d | ADC: %u | Seq: %u | Status: %s\n",
                ZONE_ID, adc, pkt.seq_num, (res == ESP_OK) ? "OK" : "FAIL");

  delay(2000);
}
