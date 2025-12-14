#include <esp_now.h>
#include <WiFi.h>
#include <esp_sleep.h>
#include <esp_wifi.h>

#define BUTTON_PIN 33     // PIR Sensor Pin
#define BATTERY_PIN 35    // ADC Pin
#define WIFI_CHANNEL 1    
#define RETRY_TIMEOUT_MS 2000 // Retry for up to 2 seconds

bool deliveryFailed = true;
// --- YOUR RECEIVER MAC ADDRESS ---
uint8_t receiverMAC[] = {0xB0, 0xB2, 0x1C, 0x0B, 0x25, 0x64};

typedef struct {
  bool switchState;
  float batteryVoltage;
  bool batteryUpdate;
} struct_message;

struct_message myData;
esp_now_peer_info_t peerInfo;

volatile bool sendComplete = false;
volatile bool sendSuccess = false;

// Read Battery
float readBattery() {
  int raw = analogRead(BATTERY_PIN);
  return (raw / 4095.0) * 3.3 ;
}

// Callback
void OnDataSent(const uint8_t *mac_addr, esp_now_send_status_t status) {
  sendSuccess = (status == ESP_NOW_SEND_SUCCESS);
  sendComplete = true;
}

// NEW: Send with 2 Second Timeout
bool sendDataWithRetry() {
  unsigned long startAttempt = millis();
  
  // Keep trying until 2 seconds have passed
  while (millis() - startAttempt < RETRY_TIMEOUT_MS) {
    sendComplete = false;
    esp_err_t result = esp_now_send(receiverMAC, (uint8_t *)&myData, sizeof(myData));

    // Wait for callback (max 100ms to prevent hanging)
    unsigned long wait = millis();
    while (!sendComplete && (millis() - wait < 100)) {
      delay(1);
    }

    if (sendSuccess) {
      return true; // Sent successfully!
    }
    
    // If failed, wait a tiny bit before retrying
    Serial.println("Retry sending...");
    delay(50); 
  }
  
  return false; // Failed after 2 seconds
}

void setup() {
  Serial.begin(115200);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(BATTERY_PIN, INPUT); 

  WiFi.mode(WIFI_STA);
  esp_wifi_set_channel(WIFI_CHANNEL, WIFI_SECOND_CHAN_NONE);
  esp_wifi_set_protocol(WIFI_IF_STA, WIFI_PROTOCOL_LR);
  esp_wifi_set_max_tx_power(84); 

  if (esp_now_init() != ESP_OK) return;
  esp_now_register_send_cb(OnDataSent);

  memcpy(peerInfo.peer_addr, receiverMAC, 6);
  peerInfo.channel = WIFI_CHANNEL;
  peerInfo.encrypt = false;
  if (esp_now_add_peer(&peerInfo) != ESP_OK) return;

  // --- PREPARE DATA ---
  myData.batteryVoltage = readBattery()+0.14; 

  // Check Wake Cause
  bool isPIR = (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT1 || esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_UNDEFINED);

  if (isPIR) {
    // --- MOTION EVENT ---
    myData.switchState = true;
    myData.batteryUpdate = false; 
    
    Serial.print("Motion Alert! Bat: ");
    Serial.println(myData.batteryVoltage);

    if (sendDataWithRetry()) {
       Serial.println(">> Delivered!");
       deliveryFailed=1;
    } else {
       Serial.println(">> Delivery Failed (Receiver absent?)");
       deliveryFailed=0;
    }

    // Wait for PIR Reset
    Serial.println("Waiting for PIR to reset...");
    unsigned long t = millis();
    while (digitalRead(BUTTON_PIN) == HIGH) {
      delay(100);
      if (millis() - t > 3000) break; 
    }
  }
  else {
    // --- TIMER EVENT (3 MIN) ---
    myData.switchState = false;
    myData.batteryUpdate = true;
    
    Serial.print("Battery Update! Bat: ");
    Serial.println(myData.batteryVoltage);
    
    sendDataWithRetry();
  }

  // --- SLEEP SETUP ---
  if(!deliveryFailed){
    Serial.println("Skipping Sleep to retry delivery...");
  esp_sleep_enable_ext1_wakeup(1ULL << BUTTON_PIN, ESP_EXT1_WAKEUP_ANY_HIGH);
  esp_sleep_enable_timer_wakeup(180ULL * 1000000ULL); // 3 Minutes
  } else{
  esp_sleep_enable_ext1_wakeup(1ULL << BUTTON_PIN, ESP_EXT1_WAKEUP_ANY_HIGH);
  esp_sleep_enable_timer_wakeup(10ULL * 1000000ULL); // 3 Minutes
  }
  Serial.println("Sleeping...");
  esp_deep_sleep_start();
}

void loop() {}