#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include "secrets.h"
// --- Configuration ---


const char* MQTT_HOST     = "192.168.29.106";
const int   MQTT_PORT     = 1883;
const char* MQTT_USER     = "esp32_sensor";
const char* MQTT_TOPIC    = "homelab/esp32/wifi";
const char* NODE_NAME     = "esp32-node-1";

const unsigned long PUBLISH_INTERVAL_MS = 30000;
unsigned long lastPublish = 0;

WiFiClient espClient;
PubSubClient mqtt(espClient);

void connectWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;
  Serial.printf("Connecting to Wi-Fi: %s", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.printf("\nWi-Fi connected | IP: %s | Channel: %d\n",
                WiFi.localIP().toString().c_str(), WiFi.channel());
}

void connectMQTT() {
  while (!mqtt.connected()) {
    Serial.print("Connecting to Mosquitto...");
    if (mqtt.connect(NODE_NAME, MQTT_USER, MQTT_PASS)) {
      Serial.println("connected.");
    } else {
      Serial.printf("failed (rc=%d), retrying in 3s\n", mqtt.state());
      delay(3000);
    }
  }
}

void publishTelemetry() {
  int32_t rssi = WiFi.RSSI();
  int32_t currentCh = WiFi.channel();
  int n = WiFi.scanNetworks(false, true);
  int sameChannelCount = 0;

  for (int i = 0; i < n; i++) {
    if (WiFi.channel(i) == currentCh) {
      sameChannelCount++;
    }
  }
  WiFi.scanDelete();

  char payload[256];
  snprintf(payload, sizeof(payload),
    "{\"node\":\"%s\",\"ssid\":\"%s\",\"rssi\":%ld,\"channel\":%ld,\"nearby_aps\":%d,\"same_channel_aps\":%d,\"free_heap\":%u,\"uptime_s\":%lu}",
    NODE_NAME,
    WIFI_SSID,
    (long)rssi,
    (long)currentCh,
    n,
    sameChannelCount,
    ESP.getFreeHeap(),
    millis() / 1000
  );

  if (mqtt.publish(MQTT_TOPIC, payload)) {
    Serial.printf("Published: %s\n", payload);
  } else {
    Serial.println("MQTT publish failed.");
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  connectWiFi();
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  connectMQTT();
  publishTelemetry();
  lastPublish = millis();
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) connectWiFi();
  if (!mqtt.connected()) connectMQTT();
  mqtt.loop();

  if (millis() - lastPublish >= PUBLISH_INTERVAL_MS) {
    lastPublish = millis();
    publishTelemetry();
  }
}
