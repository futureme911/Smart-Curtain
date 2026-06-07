#include "thingProperties.h"
#include <Firebase_ESP_Client.h>
#include "addons/TokenHelper.h"
#include "addons/RTDBHelper.h"
#include <WiFi.h>
#include <DHT.h>  // DHT sensor library

// --- WiFi Credentials ---
const char* ssid = "MarvinGlobe";
const char* password = "Marvin261505";

// --- Firebase Credentials ---
#define API_KEY "AIzaSyBtOT6bvrbfa7oDu3RUsXqnFWrNS9ejT8s"
#define DATABASE_URL "curtain-4fcf6-default-rtdb.asia-southeast1.firebasedatabase.app/"

// --- Firebase Objects ---
FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;

unsigned long sendDataPrevMillis = 0;
bool signupOK = false;

// --- Motor Control Pins ---
const int RELAY_IN1 = 14;
const int RELAY_IN2 = 27;
const int RELAY_IN3 = 26;

// --- LED Indicators ---
const int LED_PIN = 2;
const int MODE_LED_PIN = 4;

// --- Sensors and Button ---
const int LDR_PIN = 34;
const int BUTTON_PIN = 25;
const int DHTPIN = 32;
#define DHTTYPE DHT11

DHT dht(DHTPIN, DHTTYPE);  // DHT sensor object

// --- Threshold for auto mode ---
#define LIGHT_THRESHOLD 3000

bool autoMode = false;
bool lastButtonState = HIGH;
int lightValue = 0;
bool curtain = false;  // Curtain state: false = closed, true = open

void setup() {
  Serial.begin(115200);
  delay(1500);

  // Connect to WiFi
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    Serial.println("Connecting to WiFi...");
    delay(1000);
  }
  Serial.println("Connected to WiFi");

  // --- Configure Firebase ---
  config.api_key = API_KEY;
  config.database_url = DATABASE_URL;

  if (Firebase.signUp(&config, &auth, "", "")) {
    Serial.println("SignUp OK");
    signupOK = true;
  } else {
    Serial.printf("SignUp Failed: %s\n", config.signer.signupError.message.c_str());
  }

  config.token_status_callback = tokenStatusCallback;
  Firebase.begin(&config, &auth);

  // --- Pin Modes ---
  pinMode(RELAY_IN1, OUTPUT);
  pinMode(RELAY_IN2, OUTPUT);
  pinMode(RELAY_IN3, OUTPUT);
  pinMode(LED_PIN, OUTPUT);
  pinMode(MODE_LED_PIN, OUTPUT);
  pinMode(LDR_PIN, INPUT);
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  dht.begin();  // Initialize DHT sensor

  stopAllMotors();
  updateModeLED();

  // --- IoT Cloud ---
  initProperties();
  ArduinoCloud.begin(ArduinoIoTPreferredConnection);
  setDebugMessageLevel(2);
  ArduinoCloud.printDebugInfo();

  Serial.println("System started in MANUAL mode.");
}

void loop() {
  ArduinoCloud.update();
  checkButton();

  // --- Read LDR Sensor ---
  lightValue = analogRead(LDR_PIN);
  Serial.print("LDR Value: ");
  Serial.println(lightValue);

  // --- Read DHT Sensor ---
  float temperature = dht.readTemperature();
  float humidity = dht.readHumidity();

  // --- Send data to Firebase every 5 seconds ---
  if (Firebase.ready() && signupOK && (millis() - sendDataPrevMillis > 5000 || sendDataPrevMillis == 0)) {
    sendDataPrevMillis = millis();

    // Send LDR value
    if (Firebase.RTDB.setInt(&fbdo, "Sensor/LDR", lightValue)) {
      Serial.println("LDR value sent to Firebase.");
    } else {
      Serial.print("Failed to send LDR: ");
      Serial.println(fbdo.errorReason());
    }

    // Send temperature
    if (!isnan(temperature)) {
      if (Firebase.RTDB.setFloat(&fbdo, "Sensor/Temperature", temperature)) {
        Serial.println("Temperature sent to Firebase.");
      } else {
        Serial.print("Failed to send temperature: ");
        Serial.println(fbdo.errorReason());
      }
    }

    // Send humidity
    if (!isnan(humidity)) {
      if (Firebase.RTDB.setFloat(&fbdo, "Sensor/Humidity", humidity)) {
        Serial.println("Humidity sent to Firebase.");
      } else {
        Serial.print("Failed to send humidity: ");
        Serial.println(fbdo.errorReason());
      }
    }
  }

  // --- Auto Curtain Logic ---
  if (autoMode) {
    if (lightValue > LIGHT_THRESHOLD && curtain) {
      operateCurtain(false);  // Too bright, close curtain
    } else if (lightValue <= LIGHT_THRESHOLD && !curtain) {
      operateCurtain(true);   // Too dark, open curtain
    }
    delay(2000);  // Small delay between auto actions
  }
}

// --- Toggle Mode via Button ---
void checkButton() {
  bool currentState = digitalRead(BUTTON_PIN);
  if (lastButtonState == HIGH && currentState == LOW) {
    autoMode = !autoMode;
    updateModeLED();
    Serial.print("Mode changed to: ");
    Serial.println(autoMode ? "AUTO" : "MANUAL");
    delay(300);  // Debounce
  }
  lastButtonState = currentState;
}

// --- Update Mode Indicator LED ---
void updateModeLED() {
  digitalWrite(MODE_LED_PIN, autoMode ? HIGH : LOW);
}

// --- Operate Curtain Motor ---
void operateCurtain(bool open) {
  curtain = open;

  if (open) {
    Serial.println("Opening curtain...");
    digitalWrite(LED_PIN, HIGH);
    digitalWrite(RELAY_IN1, HIGH);
    digitalWrite(RELAY_IN2, LOW);
    digitalWrite(RELAY_IN3, LOW);
  } else {
    Serial.println("Closing curtain...");
    digitalWrite(LED_PIN, HIGH);
    digitalWrite(RELAY_IN1, LOW);
    digitalWrite(RELAY_IN2, HIGH);
    digitalWrite(RELAY_IN3, LOW);
  }

  delay(40000);  // Time to fully open/close
  stopAllMotors();
  Serial.println(open ? "Curtain OPENED" : "Curtain CLOSED");
}

// --- Stop All Motor Movement ---
void stopAllMotors() {
  digitalWrite(RELAY_IN1, LOW);
  digitalWrite(RELAY_IN2, LOW);
  digitalWrite(RELAY_IN3, HIGH);
  digitalWrite(LED_PIN, LOW);
}

// --- Cloud Trigger: Curtain Control ---
void onCurtainChange() {
  if (!autoMode) {
    operateCurtain(curtain);
  } else {
    Serial.println("Ignored IoT command: in AUTO mode");
  }
}

// --- Cloud Trigger: Reserved for Future Light Control ---
void onLightsChange() {
  // Placeholder for future implementation
}
