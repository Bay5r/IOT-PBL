// Libraries needed for the project
#include <Arduino.h>
#include <Wire.h> 
#include <SPI.h>
#include <SD.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BMP280.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <WiFi.h> 
#include <MFRC522.h>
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
#define OLED_RST 27
#define OLED_CLK 18
#define OLED_MOSI 13
#define OLED_DIN 23
#define POT_PIN 35
#define FAN_LED_PIN 0
#define HELP_BUTTON_PIN 32
#define SD_CS 15
#define SD_MISO 23
#define SD_MOSI 19
#define SD_CLK 18
#define BMP280_SDA 21
#define BMP280_SCL 22







//Global variables

String uid;
const int NUM_CARDS = 2; // Number of allowed cards
const String allowedCards[NUM_CARDS] = {"A7 53 2E 06", "53 4E 04 56"}; // Allowed card UIDs
unsigned long indicatorStart = 0; // Variable to store the start time of the indicator
unsigned long indicatorTime = 0; // Variable to store the duration of the indicator


bool indicatorOn = false; // Variable to track the state of the indicator
unsigned long lastScanTime = 0; // Variable to store the last scan time

float temperature; // Variable to store the temperature reading
unsigned long lastTempRead = 0; // Variable to store the last temperature reading time
const int TEMP_INTERVAL = 2000; // Interval for temperature readings in milliseconds
const int MAX_TEMP_READINGS = 10; // Maximum number of readings to store
float temperatureReadings[MAX_TEMP_READINGS] = {0}; // Array to store the temperature readings
int readingIndex = 0; // Index for storing temperature readings
int readingCount = 0; // Count of valid temperature readings
File dataFile; // Variable For starting the Data File
String RFID_UID;
const uint8_t MASK_OCCUPIED = (1 << 0); // bit 0
const uint8_t MASK_TOO_HOT  = (1 << 1); // bit 1
const uint8_t MASK_HELP     = (1 << 2); // bit 2
uint8_t statusByte = 0;
uint8_t prevStatusByte = 0;
bool occupied = false;
float avgTempC = 0.0f;

volatile bool helpFlag = false;
volatile unsigned long lastHelpMs = 0;


// Creating library objects
Adafruit_BMP280 bmp; // Object for BMP280 sensor
MFRC522 rfid(RFID_SS, RFID_RST); // Create MFRC522 instance 
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, OLED_MOSI, OLED_CLK, OLED_DC, OLED_RST, OLED_CS); // Create SSD1306 display object


//BMP280 Functions
void storeTemperatureReading(float temp) {
  temperatureReadings[readingIndex] = temp;
  readingIndex = (readingIndex + 1) % MAX_TEMP_READINGS;
  if (readingCount < MAX_TEMP_READINGS) {
    readingCount++;
  }
}

void calculateAverageTemperature() {
  if (readingCount == 0) {
    Serial.println("No temperature readings available.");
    return;
  }
    float sum = 0;
    for (int i = 0; i < readingCount; i++) {
    sum += temperatureReadings[i];
  }
   float average = sum / readingCount;
    avgTempC = average; // Euninie- i added a variable for the average temperature to be used in the status byte
    Serial.print("Average Temperature: ");
    Serial.print(average);
    Serial.println(" C");
}

//LED Functions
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

//Turns RFID card's UID bytes into text
String getUID()
{
  String uid = "";
  for (byte i = 0; i < rfid.uid.size; i++)
  {
    if (rfid.uid.uidByte[i] < 0x10)
    {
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
// Checks if card's UID is in list of allowed cards
bool isAuthorized(String uid) { 
  for (int i = 0; i < NUM_CARDS; i++) { 
    if (uid == allowedCards[i]) 
    { 
      return true; 
    } 
  } 
  return false;
 }
 void IRAM_ATTR helpISR() {
  unsigned long now = millis();
  if (now - lastHelpMs > 200) {
    lastHelpMs = now;
    helpFlag = true; 
  } 
} 



void setup() {
  Serial.begin(115200);
  SPI.begin();
  display.begin(SSD1306_SWITCHCAPVCC);
  Wire.begin(21,22);
  Serial.println("Program Started");

  //OLED Display Code
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);

  //BMP280 Sensor Code
  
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

  // RFID code
  rfid.PCD_Init();
  delay(10);
  rfid.PCD_DumpVersionToSerial();
  Serial.println("Tap a card...");

  //LED Code
  pinMode(GREEN_LED, OUTPUT);
  pinMode(RED_LED, OUTPUT);
  //Button event interrupt for help button
  pinMode(HELP_BUTTON_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(HELP_BUTTON_PIN), helpISR, FALLING);
  // initializing Data Checking file 
  
  dataFile = SD.open("log.csv", FILE_WRITE);
  if (dataFile) {
    dataFile.print("Time,Status");
    dataFile.close();
    // Data Checkin Files's code 
   unsigned long timeInSeconds = millis() / 1000;

    RFID_UID = getUID();

  Serial.print("Status =");
  Serial.println(RFID_UID);

  dataFile = SD.open("log.csv", FILE_WRITE);
  dataFile.print(timeInSeconds);
  dataFile.print(",");
  dataFile.println(RFID_UID);
  dataFile.close();
  delay(1000);

}
  // 5 kHz PWM, 8-bit resolution (0-255)
  ledcAttach(FAN_LED_PIN, 5000, 8);
}

void loop() {
  //RFID code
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
      dataFile.print("check in"); // Euninie was here (Data checking in)
      dataFile.print(getUID());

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
    temperature = bmp.readTemperature(); 
    calculateAverageTemperature();
    lastTempRead = millis(); 
    storeTemperatureReading(temperature);
  } 
 //OLED Display Code
  display.clearDisplay();
  display.setCursor(0, 20);
  display.print("Average Temperature: ");
  display.print(temperature);
  display.println(" C");
  display.display();
// Fan speed
int potValue = analogRead(POT_PIN);
int setPointC = map(potValue, 0, 4095, 18, 30); // Map potentiometer value to temperature range (18°C to 30°C)

if (avgTempC > setPointC) {
  statusByte |= MASK_TOO_HOT;
} else {
  statusByte &= ~MASK_TOO_HOT;
}

int duty = 0;
if (occupied && avgTempC > setPointC) {
  duty = map((int)avgTempC, setPointC, setPointC + 10, 50, 255);
  if (duty > 255) duty = 255;
}
ledcWrite(FAN_LED_PIN, duty);
 
}