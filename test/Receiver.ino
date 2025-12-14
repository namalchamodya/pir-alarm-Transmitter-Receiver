#include <esp_now.h>
#include <WiFi.h>
#include <esp_wifi.h>

// --- PIN CONFIGURATION ---
#define BUZZER_PIN 2
#define GREEN_LED 18
#define RED_LED 21
#define WIFI_CHANNEL 1

// --- CONFIGURATION ---
#define TIMEOUT_MS 195000 // 3 Min 15 Sec
#define LOW_BAT_THRESHOLD 1.3

typedef struct {
  bool switchState;      
  float batteryVoltage;
  bool batteryUpdate;
} struct_message;

struct_message incomingData;

// Status Variables
unsigned long lastPacketTime = 0;
bool isConnected = true;
bool lowBatteryMode = false;

// NEW: Flag to trigger alarm safely in loop
volatile bool motionTriggered = false; 

// Timer Variables
unsigned long previousGreenMillis = 0;
unsigned long previousRedMillis = 0;
unsigned long previousBeepMillis = 0;
int greenState = LOW;
int redState = LOW;

void OnDataRecv(const uint8_t *mac, const uint8_t *data, int len) {
  memcpy(&incomingData, data, sizeof(incomingData));
  
  lastPacketTime = millis();
  isConnected = true;
  
  // Update Battery Mode
  if (incomingData.batteryVoltage < LOW_BAT_THRESHOLD) {
    lowBatteryMode = true;
  } else {
    lowBatteryMode = false;
  }

  // Check Motion - SET FLAG ONLY
  if (incomingData.switchState == true) {
    motionTriggered = true; 
  }
  
  Serial.print("Packet Received. Bat: ");
  Serial.println(incomingData.batteryVoltage);
}

// Function to play alarm (Blocking is okay here inside loop)
void playMotionAlarm() {
  Serial.println("!!! PLAYING ALARM !!!");
  for(int i=0; i<3; i++) {
    digitalWrite(BUZZER_PIN, HIGH);
    delay(200);
    digitalWrite(BUZZER_PIN, LOW);
    delay(100);
  }
}

void setup() {
  Serial.begin(115200);

  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(GREEN_LED, OUTPUT);
  pinMode(RED_LED, OUTPUT);
  
  digitalWrite(BUZZER_PIN,HIGH);
  delay(50);
  digitalWrite(BUZZER_PIN,LOW);
  digitalWrite(GREEN_LED, LOW);
  digitalWrite(RED_LED, LOW);

  WiFi.mode(WIFI_STA);
  esp_wifi_set_channel(WIFI_CHANNEL, WIFI_SECOND_CHAN_NONE);
  esp_wifi_set_protocol(WIFI_IF_STA, WIFI_PROTOCOL_LR);

  if (esp_now_init() != ESP_OK) return;
  esp_now_register_recv_cb(OnDataRecv);
  
  Serial.println("--- RECEIVER READY ---");
  lastPacketTime = millis();
}

void loop() {
  unsigned long currentMillis = millis();

  // --- 1. HANDLE MOTION ALARM FIRST ---
  if (motionTriggered) {
    playMotionAlarm();
    motionTriggered = false; // Reset flag
    // Refresh timers so LEDs don't glitch immediately after
    previousGreenMillis = millis(); 
  }

  // --- 2. CHECK TIMEOUT ---
  if (currentMillis - lastPacketTime > TIMEOUT_MS) {
    isConnected = false;
  } else {
    isConnected = true;
  }

  // --- 3. LED & BUZZER LOGIC ---
  if (isConnected) {
    // Link OK -> Blink Green
    if (currentMillis - previousGreenMillis >= 1000) {
      
      digitalWrite(GREEN_LED, 1);
    }

    if (lowBatteryMode) {
      // Low Battery -> Fast Red Blink + Beep
      if (currentMillis - previousRedMillis >= 300) {
        previousRedMillis = currentMillis;
        redState = !redState;
        digitalWrite(RED_LED, redState);
      }
      if (currentMillis - previousBeepMillis >= 5000) {
        previousBeepMillis = currentMillis;
        digitalWrite(BUZZER_PIN, HIGH);
        delay(100); 
        digitalWrite(BUZZER_PIN, LOW);
      }
    } else {
      // Battery OK -> Ensure Red/Buzzer OFF
      digitalWrite(RED_LED, LOW);
      digitalWrite(BUZZER_PIN, LOW);
    }
  } 
  else {
    // Link Lost -> Slow Red Blink
    digitalWrite(GREEN_LED, LOW);
    digitalWrite(BUZZER_PIN, LOW);
    
    if (currentMillis - previousRedMillis >= 500) {
      previousRedMillis = currentMillis;
      redState = !redState;
      digitalWrite(RED_LED, redState);
      digitalWrite(BUZZER_PIN,HIGH);
      delay(50);
      digitalWrite(BUZZER_PIN,LOW);
    }
  }
}