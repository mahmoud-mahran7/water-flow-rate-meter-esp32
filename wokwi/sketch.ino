#include <WiFi.h>
#include <PubSubClient.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <ArduinoJson.h>

// OLED Configuration
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// WiFi Configuration
const char* ssid = "Wokwi-GUEST";
const char* password = "";

// MQTT Configuration
const char* mqtt_server = "broker.hivemq.com";
const int mqtt_port = 1883;
WiFiClient espClient;
PubSubClient client(espClient);

// Pin Definitions
#define FLOW_SENSOR_PIN 27
#define BUZZER_PIN 14

// Flow Sensor Calibration
// YF-S201 datasheet: pulse frequency (Hz) = 7.5 * flow rate (L/min)
volatile int pulseCount = 0;
const float CALIBRATION_FACTOR = 7.5;

// SIMULATION_MODE = 1 -> low alert threshold so the alarm can be triggered by
//                        pressing the Wokwi push button (about 4 presses/second).
// SIMULATION_MODE = 0 -> real sensor: alert above 10 L/min.
#define SIMULATION_MODE 1
#if SIMULATION_MODE
const float ALERT_THRESHOLD = 0.5;   // L/min
#else
const float ALERT_THRESHOLD = 10.0;  // L/min
#endif

// Measurement Variables
unsigned long lastMeasurement = 0;
const unsigned long MEASURE_INTERVAL = 1000;
float flowRate = 0.0;
float totalFlow = 0.0;
bool alertStatus = false;

// ================= OLED Screens =================
void showSplashScreen() {
  display.clearDisplay();
  display.setTextSize(2);
  display.setTextColor(WHITE);
  display.setCursor(0, 0);
  display.println("Water");
  display.println("Flow");
  display.println("Meter");
  display.display();
  delay(2000);
}

void showMainScreen() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.print("Flow Rate:");
  display.setTextSize(2);
  display.setCursor(0, 15);
  display.print(flowRate, 1);
  display.println(" L/min");

  display.setTextSize(1);
  display.setCursor(0, 40);
  display.print("Total: ");
  display.print(totalFlow, 1);
  display.println(" L");

  display.setCursor(0, 55);
  display.print(alertStatus ? "ALERT! High Flow" : "Status: Normal");
  display.display();
}

void showNetworkScreen() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("Network Status:");
  display.println("---------------");
  display.print("WiFi: ");
  display.println(WiFi.status() == WL_CONNECTED ? "Connected" : "Disconnected");
  display.print("MQTT: ");
  display.println(client.connected() ? "Connected" : "Disconnected");
  display.print("IP: ");
  display.println(WiFi.localIP());
  display.display();
}

// ================= Interrupt =================
void IRAM_ATTR pulseCounter() {
  pulseCount++;
}

// ================= WiFi =================
void connectToWiFi() {
  Serial.print("Connecting to WiFi");
  display.clearDisplay();
  display.setCursor(0, 0);
  display.println("Connecting to WiFi...");
  display.display();

  WiFi.begin(ssid, password);
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 20) {
    delay(500);
    Serial.print(".");
    attempts++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWiFi Connected");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("\nWiFi Failed (Simulation Mode)");
  }
}

// ================= MQTT =================
void connectToMQTT() {
  Serial.print("Connecting to MQTT...");
  if (client.connect("ESP32_WaterFlow_Meter")) {
    Serial.println("Connected");
    client.subscribe("home/water/commands");
  } else {
    Serial.print("Failed, rc=");
    Serial.println(client.state());
  }
}

// ================= MQTT Send =================
void sendMQTTData() {
  if (client.connected()) {
    StaticJsonDocument<200> doc;
    doc["flow_rate"] = flowRate;
    doc["total_flow"] = totalFlow;
    doc["alert"] = alertStatus;

    char buffer[256];
    serializeJson(doc, buffer);
    client.publish("home/water/flow_data", buffer);
    Serial.println(buffer);
  }
}

// ================= Flow Calculation =================
void calculateFlow() {
  noInterrupts();
  int pulses = pulseCount;
  pulseCount = 0;   
  interrupts();

  // pulses per second -> L/min (Q = f / 7.5), then integrate litres over the interval
  float intervalSeconds = MEASURE_INTERVAL / 1000.0;
  flowRate = (pulses / intervalSeconds) / CALIBRATION_FACTOR;   // L/min
  totalFlow += flowRate * (intervalSeconds / 60.0);             // litres
  alertStatus = (flowRate > ALERT_THRESHOLD);

  digitalWrite(BUZZER_PIN, alertStatus ? HIGH : LOW);
}

// ================= Setup =================
void setup() {
  Serial.begin(115200);

  pinMode(FLOW_SENSOR_PIN, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);

  attachInterrupt(digitalPinToInterrupt(FLOW_SENSOR_PIN), pulseCounter, RISING);

  display.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  showSplashScreen();

  connectToWiFi();

  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(callback);   
  connectToMQTT();

  Serial.println("System Ready");
}

// ================= Loop =================
void loop() {
  if (!client.connected()) {
    connectToMQTT();
  }
  client.loop();

  if (millis() - lastMeasurement >= MEASURE_INTERVAL) {
    lastMeasurement = millis();

    calculateFlow();

    static int screen = 0;
    screen = (screen + 1) % 2;
    screen == 0 ? showMainScreen() : showNetworkScreen();

    sendMQTTData();
  }
}

// ================= MQTT Callback =================
void callback(char* topic, byte* payload, unsigned int length) {
  String message;
  for (int i = 0; i < length; i++) {
    message += (char)payload[i];
  }

  if (message == "reset") {
    totalFlow = 0.0;
    Serial.println("Total Flow Reset");
  }
}
