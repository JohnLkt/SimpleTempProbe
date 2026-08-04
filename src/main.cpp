#include <Arduino.h>
#include <DHT.h>
#include <WiFi.h>
#include "ESP32MQTTClient.h"
#include "esp_idf_version.h"

// Include local secrets header
#include "secrets.h"

// DHT pin configuration
#define DHTPIN 5        // Data pin connected to ESP32 GPIO 5
#define DHTTYPE DHT11   // DHT 11 sensor type

// Create DHT instance
DHT dht(DHTPIN, DHTTYPE);

// Feature flag: enable TLS encryption (requires port 8883)
#ifndef USE_TLS
#define USE_TLS true
#endif

#if USE_TLS
#define MQTT_PORT 8883
#define MQTT_SCHEME "mqtts://"
const char* emqx_ca_cert = Secrets::EMQX_CA_CERT;
#else
#define MQTT_PORT 1883
#define MQTT_SCHEME "mqtt://"
#endif

// Create MQTT client instance (ESP32MQTTClient)
ESP32MQTTClient mqttClient;

// Event handler for connection handling
void onMqttConnect(esp_mqtt_client_handle_t client) {
  if (mqttClient.isMyTurn(client)) {
    Serial.println("MQTT Client connected successfully!");
  }
}

// Version-compatible event dispatcher callback
#if ESP_IDF_VERSION < ESP_IDF_VERSION_VAL(5, 0, 0)
esp_err_t handleMQTT(esp_mqtt_event_handle_t event) {
  mqttClient.onEventCallback(event);
  return ESP_OK;
}
#else
void handleMQTT(void *handler_args, esp_event_base_t base,
                int32_t event_id, void *event_data) {
  (void)base;
  (void)event_id;
  auto *client = static_cast<ESP32MQTTClient *>(handler_args);
  auto *event = static_cast<esp_mqtt_event_handle_t>(event_data);
  client->onEventCallback(event);
}
#endif

void setup() {
  Serial.begin(115200);

  // Initialize the DHT sensor
  dht.begin();
  Serial.println("DHT11 Temperature Sensor Ready");

  // Connect to WiFi
  WiFi.mode(WIFI_STA);
  WiFi.begin(Secrets::WIFI_SSID, Secrets::WIFI_PASSWORD);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  Serial.printf("Connected to WiFi as %s\n", WiFi.SSID().c_str());

  // Build the connection URI (e.g., mqtt://broker.emqx.io:1883)
  String uri = String(MQTT_SCHEME) + Secrets::MQTT_SERVER_HOSTNAME + ":" + String(MQTT_PORT);
  
  // Configure MQTT client settings
  mqttClient.setURI(uri.c_str());
  mqttClient.setMqttClientName(Secrets::MQTT_CLIENT_ID);

  // Start background MQTT event loop
  mqttClient.loopStart();
}

void loop() {
  // Read temperature and humidity from the DHT sensor
  float temperature = dht.readTemperature();
  float humidity = dht.readHumidity();

  if (isnan(temperature) || isnan(humidity)) {
    Serial.println("Failed to read from DHT sensor!");
  } else {
    // Build JSON payload
    String jsonPayload = "{\"temperature\":" + String(temperature, 2) +
                         ",\"humidity\":" + String(humidity, 2) + "}";

    // Publish if connected
    if (mqttClient.isConnected()) {
      mqttClient.publish(Secrets::MQTT_TOPIC, jsonPayload.c_str());
      Serial.printf("Published to %s: %s\n", Secrets::MQTT_TOPIC, jsonPayload.c_str());
    } else {
      Serial.println("MQTT non-connected, waiting for auto-reconnect...");
    }
  }

  // Publish every 10 seconds
  delay(10000);
}