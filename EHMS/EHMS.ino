#define BLYNK_TEMPLATE_ID "TMPL6kQgNTQDQ"
#define BLYNK_TEMPLATE_NAME "energyHM"
#define BLYNK_PRINT Serial

#include "EmonLib.h"
#include <EEPROM.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <BlynkSimpleEsp32.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

#include <WebServer.h>
#include <ArduinoJson.h>

// ---------------- Webserver ----------------
WebServer server(80);

// ---------------- LCD (16x2) ----------------
LiquidCrystal_I2C lcd(0x27, 16, 2);

// ---------------- Correct PH Calibration ----------------
// ZMPT101B (230V PH grid)
float vCalibration = 83.97;     

// SCT-013-30A (1V output)
float currCalibration = 30.0;   

// ---------------- WiFi + Blynk Credentials ----------------
const char auth[] = "-O4hnFJ1pMhDxJI11igvASixxJYtIjE0";
const char ssid[] = "Jayah";
const char pass[] = "Kingbob12";

// ---------------- EmonLib Object ----------------
EnergyMonitor emon;

// ---------------- Timer ----------------
BlynkTimer timer;

// ---------------- Energy Variables ----------------
float kWh = 0.0;
unsigned long lastSampleMillis = 0;

// ---------------- EEPROM ----------------
const int EEPROM_SIZE = 64;
const int addrKWh = 0;
unsigned long lastEepromSaveMillis = 0;
const unsigned long EEPROM_SAVE_INTERVAL = 300000UL; 
float lastSavedKWh = 0.0;
const float EEPROM_SAVE_DELTA = 0.01;

// ---------------- Electricity Rate ----------------
const float ratePerkWh = 10.50;

// LCD cycling
int lcdMode = 0;
const unsigned long lcdCycleInterval = 3000;

// Calibration mode
bool calibrationMode = false;


// ======================================================
//                        SETUP
// ======================================================
void setup()
{
  Serial.begin(115200);
  delay(50);

  // Start WiFi + Blynk
  Blynk.begin(auth, ssid, pass);

  // Start local API server
  server.on("/api/status", handleStatusAPI);
  server.begin();
  Serial.println("Web API Started at: /api/status");

  // LCD
  lcd.init();
  lcd.backlight();
  lcd.clear();

  // EEPROM
  EEPROM.begin(EEPROM_SIZE);
  readEnergyDataFromEEPROM();
  lastSavedKWh = kWh;
  lastEepromSaveMillis = millis();

  // EmonLib correct pin assignment
  emon.voltage(35, vCalibration, 1.7);  
  emon.current(34, currCalibration);    

  lastSampleMillis = millis();

  // Timers
  timer.setInterval(1000L, sampleEnergy);
  timer.setInterval(lcdCycleInterval, updateLCD);
  timer.setInterval(5000L, sendEnergyDataToBlynk);

  delay(200);
}


// ======================================================
//                          LOOP
// ======================================================
void loop()
{
  Blynk.run();
  timer.run();
  server.handleClient();
}


// ======================================================
//                     SAMPLE ENERGY
// ======================================================
void sampleEnergy()
{
  emon.calcVI(20, 2000);

  unsigned long currentMillis = millis();
  float deltaHours = (currentMillis - lastSampleMillis) / 3600000.0;

  float deltaKWh = emon.realPower * deltaHours;
  kWh += deltaKWh;
  lastSampleMillis = currentMillis;

  Serial.printf("Vrms: %.2f | Irms: %.3f | P: %.2fW | kWh: %.5f\n",
                emon.Vrms, emon.Irms, emon.realPower, kWh);

  if ((millis() - lastEepromSaveMillis) >= EEPROM_SAVE_INTERVAL ||
      (kWh - lastSavedKWh) >= EEPROM_SAVE_DELTA)
  {
    saveEnergyDataToEEPROM();
    lastEepromSaveMillis = millis();
    lastSavedKWh = kWh;
  }
}


// ======================================================
//                SEND TO BLYNK
// ======================================================
void sendEnergyDataToBlynk()
{
  float cost = kWh * ratePerkWh;

  Blynk.virtualWrite(V0, emon.Vrms);
  Blynk.virtualWrite(V1, emon.Irms);
  Blynk.virtualWrite(V2, emon.realPower);
  Blynk.virtualWrite(V3, kWh);
  Blynk.virtualWrite(V4, cost);
}


// ======================================================
//                LCD UPDATE
// ======================================================
void updateLCD()
{
  lcd.clear();
  lcd.setCursor(0, 0);

  if (lcdMode == 0) {
    lcd.print("V:");
    lcd.print(emon.Vrms, 1);
    lcd.print(" I:");
    lcd.print(emon.Irms, 2);
  }

  else if (lcdMode == 1) {
    lcd.print("P:");
    lcd.print(emon.realPower, 1);
    lcd.print("W");
  }

  else if (lcdMode == 2) {
    lcd.print("kWh:");
    lcd.print(kWh, 3);
  }

  else if (lcdMode == 3) {
    lcd.print("Cost: ");
    lcd.print(kWh * ratePerkWh, 2);
  }

  lcdMode = (lcdMode + 1) % 4;
}


// ======================================================
//                  EEPROM FUNCTIONS
// ======================================================
void readEnergyDataFromEEPROM()
{
  EEPROM.get(addrKWh, kWh);

  if (!isfinite(kWh) || kWh < 0.0 || kWh > 1e6)
  {
    kWh = 0.0;
    saveEnergyDataToEEPROM();
  }
}

void saveEnergyDataToEEPROM()
{
  EEPROM.put(addrKWh, kWh);
  EEPROM.commit();
}


// ======================================================
//               WEB API ROUTE (JSON)
// ======================================================
void handleStatusAPI()
{
  StaticJsonDocument<256> doc;

  doc["voltage"] = emon.Vrms;
  doc["current"] = emon.Irms;
  doc["power"]   = emon.realPower;
  doc["kWh"]     = kWh;
  doc["cost"]    = kWh * ratePerkWh;

  String json;
  serializeJson(doc, json);

  server.send(200, "application/json", json);
}
