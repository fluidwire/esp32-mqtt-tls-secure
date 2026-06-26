/*
 * ESP32 Secure MQTT (TLS)
 * -----------------------
 * Connects to an MQTT broker over TLS (port 8883) with server-certificate
 * validation against a CA certificate, then publishes DHT22 temperature &
 * humidity to a topic every 30 seconds. This is the "do it properly" upgrade
 * to esp32-mqtt-publisher: the link is encrypted and the broker's identity is
 * verified, so credentials and readings aren't sent in the clear.
 *
 * Required libraries (install via Library Manager):
 *   - "PubSubClient" by Nick O'Leary
 *   - "DHT sensor library" by Adafruit
 *   - "Adafruit Unified Sensor" by Adafruit (pulled in by DHT lib)
 *   WiFiClientSecure is built into the ESP32 Arduino core.
 *
 * Board: any ESP32 dev board (ESP32 core for Arduino installed via Boards Mgr)
 *
 * Wiring:
 *   DHT22 VCC  -> ESP32 3V3
 *   DHT22 GND  -> ESP32 GND
 *   DHT22 DATA -> ESP32 GPIO4 (with 10k pull-up to 3V3)
 *
 * Setup:
 *   1. Copy config.h.example to config.h
 *   2. Edit config.h with your WiFi creds, broker host/port, and the broker's
 *      CA certificate (PEM). For public test.mosquitto.org TLS, use its CA.
 *   3. Flash. Open Serial Monitor at 115200.
 *
 * (c) 2026 Fluidwire. Released under the MIT License.
 * https://github.com/fluidwire
 */

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <DHT.h>
#include "config.h"

#define DHT_PIN  4
#define DHT_TYPE DHT22

const uint32_t PUBLISH_INTERVAL_MS = 30000;

WiFiClientSecure tlsClient;
PubSubClient     mqtt(tlsClient);
DHT              dht(DHT_PIN, DHT_TYPE);

uint32_t lastPublish = 0;

// Unique per-device client id derived from the ESP32's factory MAC.
char clientId[24];

void buildClientId() {
  uint64_t mac = ESP.getEfuseMac();
  snprintf(clientId, sizeof(clientId), "fluidwire_%04x%08x",
           (uint16_t)(mac >> 32), (uint32_t)mac);
}

void connectWiFi() {
  Serial.printf("WiFi: connecting to %s ", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.printf(" OK, ip=%s\n", WiFi.localIP().toString().c_str());
}

// NTP time is required so the TLS stack can check the server cert's validity
// dates. Without a real clock, certificate validation fails.
void syncClock() {
  configTime(0, 0, "pool.ntp.org", "time.nist.gov");
  Serial.print("Time: syncing via NTP ");
  time_t now = time(nullptr);
  while (now < 1700000000) {   // ~2023-11, i.e. clearly past epoch start
    delay(500);
    Serial.print(".");
    now = time(nullptr);
  }
  Serial.printf(" OK, epoch=%ld\n", (long)now);
}

void connectMQTT() {
  tlsClient.setCACert(MQTT_CA_CERT);   // validate the broker against this CA
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  while (!mqtt.connected()) {
    Serial.printf("MQTT/TLS: connecting to %s:%u as %s ... ",
                  MQTT_HOST, MQTT_PORT, clientId);
    bool ok = strlen(MQTT_USER) > 0
      ? mqtt.connect(clientId, MQTT_USER, MQTT_PASSWORD)
      : mqtt.connect(clientId);
    if (ok) {
      Serial.println("OK (TLS handshake + auth)");
    } else {
      // rc -2 here usually means the TLS handshake itself failed (bad CA / clock).
      char err[128];
      tlsClient.lastError(err, sizeof(err));
      Serial.printf("FAIL rc=%d tls=\"%s\", retry in 5s\n", mqtt.state(), err);
      delay(5000);
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(200);
  buildClientId();
  dht.begin();
  connectWiFi();
  syncClock();
  connectMQTT();
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) connectWiFi();
  if (!mqtt.connected()) connectMQTT();
  mqtt.loop();

  uint32_t now = millis();
  if (now - lastPublish < PUBLISH_INTERVAL_MS) return;
  lastPublish = now;

  float t = dht.readTemperature();
  float h = dht.readHumidity();
  if (isnan(t) || isnan(h)) {
    Serial.println("DHT read failed, skipping publish");
    return;
  }

  char payload[96];
  snprintf(payload, sizeof(payload),
           "{\"temperature\":%.1f,\"humidity\":%.1f}", t, h);

  if (mqtt.publish(MQTT_TOPIC, payload)) {
    Serial.printf("publish %s -> %s\n", MQTT_TOPIC, payload);
  } else {
    Serial.println("publish failed");
  }
}
