// Libraries needed for the project
  //Sensor Libraries
#include <Arduino.h>
#include <Wire.h> 
#include <SPI.h>
#include <SD.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BMP280.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <MFRC522.h>
#include <ArduinoJson.h>

  //WiFi Library 
#include <WiFi.h> 
#include <WebServer.h>
// BLE Library if selected as +1
#include "BLE_UART.h"

// Pin definitions
#define RFID_SS 5
#define RFID_RST 27
#define RFID_MOSI 23
#define RFID_MISO 19
#define RFID_SCK 18

#define GREEN_LED 16
#define RED_LED 17

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_DC 25
#define OLED_CS 33
#define OLED_RST 26

#define HELP_BUTTON_PIN 32
#define FAN_LED_PIN 13
#define POT_PIN 34
#define SD_CS 4


//Global variables
  // Variables for RFID card access control
String uid;
const int NUM_CARDS = 2; // Number of allowed cards
const String allowedCards[NUM_CARDS] = {"DO 21 F9 5F", "53 4E 04 56"}; // Allowed card UIDs
unsigned long indicatorStart = 0; // Variable to store the start time of the indicator
unsigned long indicatorTime = 0; // Variable to store the duration of the indicator

  // Variables for indicator LED control
bool indicatorOn = false; // Variable to track the state of the indicator
unsigned long lastScanTime = 0; // Variable to store the last scan time
  
  // Variables for temperature reading
float temperature; // Variable to store the temperature reading
unsigned long lastTempRead = 0; // Variable to store the last temperature reading time
const int TEMP_INTERVAL = 2000; // Interval for temperature readings in milliseconds
const int MAX_TEMP_READINGS = 10; // Maximum number of readings to store
float temperatureReadings[MAX_TEMP_READINGS] = {0}; // Array to store the temperature readings
int readingIndex = 0; // Index for storing temperature readings
int readingCount = 0; // Count of valid temperature readings
float lastAverage = 0; //variable to store the last calculated average temperature
unsigned long oledHold = 0; // Variable to keep BLE message on OLED for a certain time
unsigned long lastOledUpdate = 0; //Variable to limit how often OLED is updated
  
  //Variable for WiFi and BLE
const char* ssid = "IOT PBL"; //WiFi SSID
const char* password = "12345678"; //WiFi password
bool wasConnected = false; // Variable to track BLE connection status
int messageCount = 0; // Variable to count the number of messages received over BLE
File dataFile; // Variable For starting the Data File
String RFID_UID;
const uint8_t MASK_OCCUPIED = (1 << 0); // bit 0
const uint8_t MASK_TOO_HOT  = (1 << 1); // bit 1
const uint8_t MASK_HELP     = (1 << 2); // bit 2
uint8_t statusByte = 0;
uint8_t prevStatusByte = 0;
bool occupied = false;
float avgTempC = 0.0f;
int fanDuty = 0;

volatile bool helpFlag = false;
volatile unsigned long lastHelpMs = 0;


// Creating library objects
Adafruit_BMP280 bmp; // Object for BMP280 sensor
MFRC522 rfid(RFID_SS, RFID_RST); // Create MFRC522 instance 
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT,&SPI, OLED_DC, OLED_RST, OLED_CS); // Create SSD1306 display object
WebServer server(80); // Create a web server object on port 80

//BMP280 Functions
void storeTemperatureReading(float temp) { 
  temperatureReadings[readingIndex] = temp;
  readingIndex = (readingIndex + 1) % MAX_TEMP_READINGS;
  if (readingCount < MAX_TEMP_READINGS) {
    readingCount++;
  }
}

float calculateAverageTemperature() { //Based on Lab 6
  if (readingCount == 0) {
    Serial.println("No temperature readings available.");
    avgTempC = 0.0f;
    return 0.0f;
  }
    float sum = 0.0f;
    for (int i = 0; i < readingCount; i++) {
    sum += temperatureReadings[i];
  }
    float average = sum / readingCount; // i remove "return sum /readingCount" because everything following it wouldnt execute
    avgTempC = average; // Euninie- i added a variable for the average temperature to be used in the status byte
     return average;

}

//LED Functions //Based on Lab 9 
void startIndicatorTimer(unsigned long duration)
{
  indicatorStart = millis();
  indicatorTime = duration;
  indicatorOn = true;
}

void allIndicatorsOff()
{
  digitalWrite(GREEN_LED, LOW);
  digitalWrite(RED_LED, LOW);
}

void onAccessGranted()
{
  Serial.println("ACCESS GRANTED");
  allIndicatorsOff();
  digitalWrite(GREEN_LED, HIGH);
  startIndicatorTimer(2000);
}

void onAccessDenied()
{
  Serial.println("ACCESS DENIED");
  allIndicatorsOff();
  digitalWrite(RED_LED, HIGH);
  startIndicatorTimer(1000);
}

//Turns RFID card's UID bytes into text //Based on Lab 9
String getUID(){
  String uid = "";
  for (byte i = 0; i < rfid.uid.size; i++) {
    if (rfid.uid.uidByte[i] < 0x10) {
      uid = uid + "0";
    }
    uid = uid + String(rfid.uid.uidByte[i], HEX);
    if (i < rfid.uid.size - 1)
    {
      uid = uid + " ";
    }
  }
  uid.toUpperCase();
  return uid;
}
// Checks if card's UID is in list of allowed cards //Based on Lab 9
bool isAuthorized(String uid) { 
  for (int i = 0; i < NUM_CARDS; i++) { 
    if (uid == allowedCards[i]) 
    { 
      return true; 
    } 
  } 
  return false; 
} 

//BLE OLED Funtions //Based on Lab 6
void showOnOLED(String title, String message){
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);

  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println(title);
  display.drawLine(0, 10, 127, 10, SSD1306_WHITE);

  display.setTextSize(2);
  display.setCursor(0, 16);
  display.println(message);

  display.display();
  oledHold = millis() + 3000; // Keep the message on the OLED for 3 seconds
}
//JSON Web Server Function //Based on Lab 11
void jsonReport(){  
  JsonDocument data;
  // Add key : value pairs (Common Commands: "Add a Key and Value").
  data["Room Status"] =  occupied ? "Occupied" : "Vacant";
  data["Temperature"] = lastAverage;
  data["Fan level"] = fanDuty;
  //data["Status Byte"] = map(fanDuty, 0, 255, 0, 100); // Map fan duty cycle to percentage
  String bits = String(statusByte, BIN);
  while (bits.length() < 8) {
    bits = "0" + bits;
  }
  data["Status Byte"] = bits;

  String output;
  serializeJson(data, output);
  server.send(200, "application/json", output);
}

void logEvent(const char* event, String cardUid) {
  File f = SD.open("log.csv", FILE_APPEND);
  if (!f) {
    Serial.println("Failed to open log file for writing");
    return;
  }
  f.print(millis() / 1000); // Log time in seconds
  f.print(",");
  f.print(event);
  f.print(",");
  f.println(cardUid);
  f.close();
}

//Help Button Interrupt Service Routine //Based on Lab 10
void IRAM_ATTR helpISR() {
  unsigned long currentMillis = millis();
  if (currentMillis - lastHelpMs > 200) { // Debounce time of 200 milliseconds
    helpFlag = true;
    lastHelpMs = currentMillis;
  }
}

void setup() {
  pinMode(RFID_SS, OUTPUT);
  pinMode(OLED_CS, OUTPUT); 
  digitalWrite(RFID_SS, HIGH);
  digitalWrite(OLED_CS, HIGH);
  Serial.begin(115200);
  SPI.begin();
  if (!display.begin(SSD1306_SWITCHCAPVCC)){
    Serial.println("SSD1306 allocation failed");
    while (true) delay(10); 
  }
  Wire.begin(21,22);
  bleBegin("ESP32_BLE");
  Serial.println("Program Started");

  //OLED Display Code
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.println("OLED Ready");
  display.display();
  delay(1000); // Delay for 1 second to allow time for the serial output to be printed

  //BMP280 Sensor Code //Based on Lab 6
  
  Serial.println();
  if (bmp.begin(0x76)) {
    Serial.println("BMP280 sensor initialized successfully at 0x76");
  } 
  else if (bmp.begin(0x77)) {
    Serial.println("BMP280 sensor initialized successfully at 0x77");
  }
  else {
    Serial.println("Could not find BMP280 sensor");
  }

  // RFID code //Based on Lab 9
  rfid.PCD_Init();
  delay(10);
  rfid.PCD_DumpVersionToSerial();
  Serial.println("Tap a card...");

  //LED Code
  pinMode(GREEN_LED, OUTPUT);
  pinMode(RED_LED, OUTPUT);
  
  //Based on Lab 7
  //WiFi Code
  WiFi.softAP(ssid, password);
  Serial.print("Access Point \"");
  Serial.println(WiFi.softAPSSID());
  
  //BLE Code
  Serial.println("BLE Started");

  //Based on Lab 7 and Lab 11
  //Web Server Code
  pinMode (SD_CS, OUTPUT);
  digitalWrite(SD_CS, HIGH);
  if (!SD.begin(SD_CS)) {
    Serial.println("SD init failed");
  }
  server.on("/report", jsonReport);
  server.on("/data", jsonReport);
  server.begin();
  
  //Button event interrupt for help button
  pinMode(HELP_BUTTON_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(HELP_BUTTON_PIN), helpISR, FALLING);
  
  // initializing Data Checking file  
  if (!SD.exists("/log.csv")) {
    File f = SD.open("/log.csv", FILE_WRITE);
    if (f) {
      f.println("Time,Event,Card UID");
      f.close();
    }
  }
  logEvent("boot", "N/A");
   
  

  // dataFile = SD.open("log.csv", FILE_WRITE);
  // if (dataFile) {
  //   dataFile.print("Time,Status");
  //   dataFile.close();
  //   // Data Checkin Files's code 
  //  unsigned long timeInSeconds = millis() / 1000;

  //   RFID_UID = getUID();

  // Serial.print("Status =");
  // Serial.println(RFID_UID);

  // dataFile = SD.open("log.csv", FILE_WRITE);
  // dataFile.print(timeInSeconds);
  // dataFile.print(",");
  // dataFile.println(RFID_UID);
  // dataFile.close();
  // delay(1000);

  // 5 kHz PWM, 8-bit resolution (0-255)
  ledcAttach(FAN_LED_PIN, 5000, 8)
}

void loop() {
  //RFID code //Bassed on lab 9
  if (rfid.PICC_IsNewCardPresent() && rfid.PICC_ReadCardSerial()) {
    String uid = getUID();
    Serial.print("Card UID: ");
    Serial.println(uid);

  if (isAuthorized(uid)) {
    //This is for the status byte to indicate if the locker is occupied or not
      occupied = !occupied; 
      if (occupied) {
        statusByte |= MASK_OCCUPIED;// 
      } else {
        statusByte &= ~MASK_OCCUPIED;
      }
    
      onAccessGranted();
      logEvent(occupied ? "check in" : "check out", uid); // Euninie was here (Data checking in)

    } 
  else {
      onAccessDenied();
    }
      rfid.PICC_HaltA();
  }
  if (indicatorOn == true && millis() - indicatorStart >= indicatorTime) {
    allIndicatorsOff();
    indicatorOn = false;
  }
  if (helpFlag) {
    helpFlag = false;
    statusByte |= MASK_HELP; // Set the help bit in the status byte
    dataFile.print("Help button pressed");
    dataFile.print(getUID());
  }

  //BMP280 Sensor Code
 if (millis() - lastTempRead >= TEMP_INTERVAL){
    float temperature = bmp.readTemperature(); 
    lastTempRead = millis();
    if (!isnan(temperature)){
      storeTemperatureReading(temperature);
      lastAverage = calculateAverageTemperature();
    } 
    
  } 
 //OLED Display Code
 // Currnet Issues of screen not printing avarage temperature (come back later) 
 if(millis() > oledHold && millis() - lastOledUpdate >= 1000){
  lastOledUpdate = millis();
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.print("Average Temperature: ");
  display.print(lastAverage);
  display.println(" C");
  display.display();
 } 
// Fan speed
int potValue = analogRead(POT_PIN);
int setPointC = map(potValue, 0, 4095, 18, 30); // Map potentiometer value to temperature range (18°C to 30°C)

if (avgTempC > setPointC) {
  statusByte |= MASK_TOO_HOT;
}
 else {
  statusByte &= ~MASK_TOO_HOT;
}
  if (statusByte != prevStatusByte) {
  Serial.println(statusByte, BIN);
  prevStatusByte = statusByte;
}

int duty = 0;
if (occupied && avgTempC > setPointC) {
  duty = map((int)avgTempC, setPointC, setPointC + 10, 50, 255);
  if (duty > 255) duty = 255;
}
  ledcWrite(FAN_LED_PIN , duty);
    fanDuty = duty;
  static int lastPrintedDuty = -1;
if (fanDuty != lastPrintedDuty) {
  Serial.print("fanDuty: ");
  Serial.println(fanDuty);
  lastPrintedDuty = fanDuty;
}
//ledcWrite(FAN_PWM_CHANNEL, duty);
  //fanDuty = duty; // Store the fan duty cycle for reporting

  //BLE Code  //Based on lab 8
  if (bleIsConnected() == true && wasConnected == false){
    wasConnected = true;
    Serial.println("Phone Connected");
    showOnOLED("BLE Status", "Connected");
}
  if (bleIsConnected() == false && wasConnected == true){
    wasConnected = false;
    Serial.println("Phone Disconnected");
    showOnOLED("BLE Status", "Disconnected");
  }
    //Message Handling
    if (bleMessageAvailable() == true){
      String message = bleReadMessage();
      messageCount = messageCount + 1;
      Serial.print("Received Message: ");
      Serial.println(message);
      String title = "BLE Message " + String(messageCount);
      showOnOLED(title, message);
      bleSend("Message Received");
    }

    //Web Server Code
  server.handleClient(); 
}
}
