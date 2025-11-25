#include <WiFi.h>
#include <HTTPClient.h>
#include <DHT.h>
#include <ArduinoJson.h>

#define DHTPIN 4
#define DHTTYPE DHT11
DHT dht(DHTPIN, DHTTYPE);

#define LED_BUILTIN 2
#define MQ2_PIN 34
#define BUZZER 21
#define FAN_PIN 22

bool alertMode = false;
unsigned long lastBlink = 0;
bool ledState = LOW;

const char* ssid = "ok";
const char* password = "11111111";
const char* server = "http://10.134.14.39/monitoring-server/api";
const char* DEVICE_NAME = "esp32-unit-001";

unsigned long lastSend = 0;
const unsigned long sendInterval = 1000;
unsigned long lastPoll = 0;
const unsigned long pollInterval = 1000;

float asapValue = 0;
int retries = 0;

String ledMode = "AUTO";
String buzzerMode = "AUTO";
String fanMode = "AUTO";

void setup() {
  Serial.begin(115200);
  dht.begin();

  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, LOW);

  pinMode(BUZZER, OUTPUT);
  digitalWrite(BUZZER, LOW);

  pinMode(FAN_PIN, OUTPUT);
  digitalWrite(FAN_PIN, LOW);

  pinMode(MQ2_PIN, INPUT);

  Serial.println("Connecting to WiFi...");
  WiFi.begin(ssid, password);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
    retries++;
    if (retries > 20) {
      Serial.println("Failed to connect to WiFi.");
      return;
    }
  }

  Serial.println("\nWiFi Connected!");
  Serial.print("ESP32 IP: ");
  Serial.println(WiFi.localIP());
  Serial.println("System Ready!\n");

  getControlFromServer();
}

void loop() {
  unsigned long now = millis(); // Hitung waktu dulu setiap loop

  float h = dht.readHumidity();
  float t = dht.readTemperature();
  asapValue = analogRead(MQ2_PIN);

  if (isnan(h) || isnan(t)) {
    Serial.println("⚠️ Error: Failed reading DHT11");
    delay(1000);
    return;
  }

  alertMode = (h > 80 || t > 30 || asapValue > 600);

  Serial.println("===== SENSOR DATA =====");
  Serial.printf("Humidity     : %.2f %%\n", h);
  Serial.printf("Temperature  : %.2f °C\n", t);
  Serial.printf("MQ2 Smoke    : %.0f\n", asapValue);
  Serial.printf("Alert Mode   : %s\n", alertMode ? "ON" : "OFF");

  if (now - lastSend >= sendInterval) {
    lastSend = now;
    sendSensorData(h, t, asapValue);
  }

  if (now - lastPoll >= pollInterval) {
    lastPoll = now;
    getControlFromServer();
  }

  applyControl(now);

  Serial.println("=======================\n");
  delay(500);
}

void applyControl(unsigned long now) {

  if (ledMode == "AUTO") {
    if (alertMode) {
      if (now - lastBlink >= 500) { // blink tiap 0.5 detik
        ledState = !ledState;
        digitalWrite(LED_BUILTIN, ledState);
        lastBlink = now;
      }
    } else {
      digitalWrite(LED_BUILTIN, LOW);
    }
  } else if (ledMode == "MUTE") {
    digitalWrite(LED_BUILTIN, LOW);
  }


  if (buzzerMode == "AUTO") {
    digitalWrite(BUZZER, alertMode ? HIGH : LOW);
  } else if (buzzerMode == "MUTE") {
    digitalWrite(BUZZER, LOW);
  }

  if (fanMode == "AUTO") {
    digitalWrite(FAN_PIN, asapValue > 600 ? LOW : HIGH);
  } else if (fanMode == "ON") {
    digitalWrite(FAN_PIN, LOW);
  } else if (fanMode == "OFF") {
    digitalWrite(FAN_PIN, HIGH);
  }
}

void getControlFromServer() {
  if (WiFi.status() == WL_CONNECTED) {
    HTTPClient http;
    String url = String(server) + "/getControl.php?device_name=" + DEVICE_NAME;
    http.begin(url);

    int code = http.GET();

    if (code == 200) {
      String payload = http.getString();
      Serial.println("Control Response: " + payload);

      StaticJsonDocument<256> doc;
      DeserializationError err = deserializeJson(doc, payload);

      if (!err && doc["status"] == "ok") {
        ledMode = doc["led"].as<String>().c_str();
        buzzerMode = doc["buzzer"].as<String>().c_str();
        fanMode = doc["kipas"].as<String>().c_str();
      }
    }
    http.end();
  }
}

void sendSensorData(float h, float t, float asapValue) {
  if (WiFi.status() == WL_CONNECTED) {
    HTTPClient http;
    String url = String(server) + "/sendSensor.php";
    http.begin(url);
    http.addHeader("Content-Type", "application/json");

    StaticJsonDocument<256> doc;
    doc["device_name"] = DEVICE_NAME;
    doc["suhu"] = t;
    doc["kelembapan"] = h;
    doc["asap"] = asapValue;
    doc["alert"] = alertMode ? 1 : 0;

    String body;
    serializeJson(doc, body);
    int code = http.POST(body);

    if (code > 0) {
      Serial.printf("Data Sent: %s\n", http.getString().c_str());
    } else {
      Serial.println("Send failed");
    }

    http.end();
  }
}