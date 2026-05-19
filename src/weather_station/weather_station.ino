#include <LiquidCrystal.h>
#include <TimerOne.h>
#include <Ethernet.h>
#include <PubSubClient.h>

/*
================================================
  NETWORK & MQTT CONFIGURATION
================================================
*/
byte         mqttServerIP[] = { 10, 6, 0, 23 };
unsigned int mqttPort       = 1883;
static uint8_t mymac[6]     = { 0x44, 0x76, 0x58, 0x10, 0x00, 0x62 };
char*        clientId       = "EMB_group";
#define      TOPIC          "ICT4_out_2020"

EthernetClient ethClient;
PubSubClient   mqttClient(mqttServerIP, mqttPort, ethClient);

/*
================================================
  LCD CONFIGURATION
  Pins: RS=8, EN=7, D4=6, D5=5, D6=4, D7=3
================================================
*/
const byte rs = 8, en = 7, d4 = 6, d5 = 5, d6 = 4, d7 = 3;
LiquidCrystal lcd(rs, en, d4, d5, d6, d7);

/*
================================================
  TIMING CONFIGURATION
================================================
*/
const unsigned long MQTT_INTERVAL = 5000; // 5 seconds
unsigned long lastPublishTime     = 0;

/*
================================================
  SEND MODE (controlled by button)
  0 = Analog only (sound)
  1 = Digital only (wind speed)
  2 = Both
================================================
*/
#define MODE_ANALOG   0
#define MODE_DIGITAL  1
#define MODE_BOTH     2

int  sendMode              = MODE_ANALOG; // default mode on startup
const int BUTTON_PIN       = 9;
bool lastButtonState       = LOW;
unsigned long lastDebounce = 0;
const unsigned long DEBOUNCE_DELAY = 50; // ms

/*
================================================
  WIND SENSOR (Digital - Frequency counter)
  Input: Pin 2 (interrupt)
  Transfer function: U = -0.24 + F * 0.699
================================================
*/
volatile unsigned long pulseCount = 0;
volatile float         frequency  = 0.0;
volatile bool          newReading = false;

/*
================================================
  SOUND SENSOR (Analog - A0)
================================================
*/
//const int SOUND_PIN    = A0;
const int delayForSampleMs = 100;
const int SAMPLE_SIZE  = 10; // samples for averaging

/*
================================================
  FORWARD DECLARATIONS
================================================
*/
void pulseISR();
void timerISR();
void updateDisplay(float windSpeed, float soundVal);
void publishData(float windSpeed, float soundVal);
bool connectMQTT();
void fetchAndDisplayIP();
float readAverageAnalog(int delayBetweenMs, int samples);
String getModeLabel();

/*
================================================
  ISR: Count falling edges from wind sensor
================================================
*/
void pulseISR() {
  pulseCount++;
}

/*
================================================
  TIMER ISR: Fires every 1 second
  Accumulates 10 ticks = 10 second gate
  for frequency measurement
================================================
*/
void timerISR() {
  static byte tickCount = 0;
  tickCount++;

  if (tickCount >= 10) {
    frequency  = (float)pulseCount / 10.0;
    pulseCount = 0;
    tickCount  = 0;
    newReading = true;
  }
}

/*
================================================
  SETUP
================================================
*/
void setup() {
  Serial.begin(9600);

  // defining the pinmode for the analog A0
  pinMode(A0,INPUT);

  // LCD
  lcd.begin(20, 4);
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("EMB Group Starting..");

  // Pins
  pinMode(BUTTON_PIN, INPUT);
  pinMode(2, INPUT); // wind sensor — external pull-down

  // Wind sensor interrupt
  attachInterrupt(digitalPinToInterrupt(2), pulseISR, FALLING);

  // Timer1 — 1 second tick for frequency gate
  Timer1.initialize(1000000);
  Timer1.attachInterrupt(timerISR);

  // Ethernet
  if (Ethernet.begin(mymac) == 0) {
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Ethernet FAILED");
    Serial.println("Ethernet init failed");
  } else {
    Serial.print("IP: ");
    Serial.println(Ethernet.localIP());
  }

  delay(1500);
  lcd.clear();
}

/*
================================================
  MAIN LOOP
================================================
*/
void loop() {

  // --- Read sensors ---
  float soundVal = readAverageAnalog(delayForSampleMs, SAMPLE_SIZE);

  // safely copy volatile frequency value
  noInterrupts();
  float freqCopy = frequency;
  interrupts();

  // Transfer function from anemometer datasheet
  // U (m/s) = -0.24 + F(Hz) * 0.699
  float windSpeed = -0.24 + (freqCopy * 0.699);
  if (windSpeed < 0) windSpeed = 0; // clamp negative values at calm wind

  // --- Button: cycle through send modes ---
  handleButton();

  // --- Update LCD display ---
  updateDisplay(windSpeed, soundVal);

  // --- Publish to MQTT every 50 seconds ---
  unsigned long now = millis();
  if (now - lastPublishTime >= MQTT_INTERVAL) {
    lastPublishTime = now;
    publishData(windSpeed, soundVal);
  }

} // end loop()

/*
================================================
  BUTTON HANDLER
  Short press cycles through modes:
  Analog → Digital → Both → Analog ...
================================================
*/
void handleButton() {
  bool currentState = digitalRead(BUTTON_PIN);

  // Simple debounce
  if (currentState == HIGH && lastButtonState == LOW) {
    if (millis() - lastDebounce > DEBOUNCE_DELAY) {
      sendMode = (sendMode + 1) % 3; // cycle 0 → 1 → 2 → 0
      lastDebounce = millis();
      lcd.clear(); // clear to redraw mode indicator cleanly
      Serial.print("Mode changed to: ");
      Serial.println(getModeLabel());
    }
  }
  lastButtonState = currentState;
}

/*
================================================
  LCD DISPLAY UPDATE
  Line 0: IP address
  Line 1: Wind speed
  Line 2: Sound value
  Line 3: Current send mode + countdown
================================================
*/
void updateDisplay(float windSpeed, float soundVal) {

  // Line 0: IP
  lcd.setCursor(0, 0);
  lcd.print("IP:");
  lcd.setCursor(4, 0);
  lcd.print(Ethernet.localIP());

  // Line 1: Wind Speed
  lcd.setCursor(0, 1);
  lcd.print("Wind:");
  lcd.setCursor(6, 1);
  lcd.print(windSpeed, 2);
  lcd.print(" m/s  ");

  // Line 2: Sound sensor
  lcd.setCursor(0, 2);
  lcd.print("Snd: ");
  lcd.setCursor(5, 2);
  lcd.print(soundVal, 1);
  lcd.print("      ");

  // Line 3: Current mode indicator
  lcd.setCursor(0, 3);
  lcd.print("Send:");
  lcd.setCursor(6, 3);
  lcd.print(getModeLabel());
  lcd.print("          "); // clear leftover chars
}

/*
================================================
  RETURNS HUMAN-READABLE MODE LABEL
================================================
*/
String getModeLabel() {
  switch (sendMode) {
    case MODE_ANALOG:  return "ANALOG ";
    case MODE_DIGITAL: return "DIGITAL";
    case MODE_BOTH:    return "BOTH   ";
    default:           return "???    ";
  }
}

/*
================================================
  PUBLISH DATA TO MQTT
  JSON format required by server:
  IOTJS={"S_name1":"...","S_value1":...}
================================================
*/
void publishData(float windSpeed, float soundVal) {

  // Ensure MQTT connection
  if (!mqttClient.connected()) {
    if (!connectMQTT()) {
      Serial.println("MQTT publish skipped: not connected");
      return;
    }
  }

  char buffer[128]; // message buffer

  if (sendMode == MODE_ANALOG) {
    // --- Sound sensor only ---
    sprintf(buffer,
      "IOTJS={\"S_name1\":\"EMB_sound\",\"S_value1\":%d}",
      (int)soundVal
    );

  } else if (sendMode == MODE_DIGITAL) {
    // --- Wind speed only ---
    // multiply by 100, send as int to avoid float formatting issues
    // server receives e.g. 234 which it interprets as 2.34 m/s
    sprintf(buffer,
      "IOTJS={\"S_name1\":\"EMB_windSpeed\",\"S_value1\":%d}",
      (int)(windSpeed * 100)
    );

  } else {
    // --- Both sensors ---
    sprintf(buffer,
      "IOTJS={\"S_name1\":\"EMB_sound\",\"S_value1\":%d,"
             "\"S_name2\":\"EMB_windSpeed\",\"S_value2\":%d}",
      (int)soundVal,
      (int)(windSpeed * 100)
    );
  }

  // Publish and report result
  if (mqttClient.publish(TOPIC, buffer)) {
    Serial.print("Published: ");
    Serial.println(buffer);
  } else {
    Serial.println("Publish FAILED");
  }
}

/*
================================================
  CONNECT TO MQTT BROKER
  Returns true if successful
================================================
*/
bool connectMQTT() {
  Serial.print("Connecting to MQTT... ");
  if (mqttClient.connect(clientId)) {
    Serial.println("Connected OK");
    return true;
  }
  Serial.println("Failed");
  return false;
}

/*
================================================
  READ AVERAGE ANALOG VALUE
  Takes N samples with no delay between them
================================================
*/
float readAverageAnalog(int delayBetweenMs, int samples) {
  unsigned long sum = 0;
  for (int i = 0; i < samples; i++) {
    sum += analogRead(A0);
    if (delayBetweenMs > 0) delay(delayBetweenMs);
  }
  return (float)sum / samples;
}
