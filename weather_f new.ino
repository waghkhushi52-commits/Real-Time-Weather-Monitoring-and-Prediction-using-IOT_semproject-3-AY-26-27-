// P10 HUB12 x8 panels + OpenWeather + ThingSpeak upload | ESP8266 + DMDESP v1.1.2 (farid1991)
// Zones (2 panels each): TMP | HUM | MAX | MIN  -> label panel + value panel
// Every 60 s: reads OpenWeather, shows it on the display, and sends it to ThingSpeak for the website.
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <ArduinoJson.h>   // v6.x
#include <DMDESP.h>
#include <time.h>
#include <fonts/Mono5x7.h>
#include <fonts/SystemFont5x7.h>
#include <fonts/DejaVuSans9.h>
#include <fonts/DejaVuSansItalic9.h>
#include <fonts/DejaVuSansBold9.h>
#include <fonts/Corsiva_12.h>
#include <fonts/Droid_Sans_12.h>
#include <fonts/Arial14.h>
#include <fonts/Arial_bold_14.h>
#include <fonts/Arial_Black_16.h>
#include <fonts/Droid_Sans_16.h>

// ---- EDIT THESE ----
int LABEL_SIZE_LEVEL = 9;
int VALUE_SIZE_LEVEL = 7;
int BRIGHTNESS_LEVEL = 20;   // 1-20

const char* WIFI_SSID = "ABC";
const char* WIFI_PASSWORD = "abc@123456";
const char* OWM_URL = "http://api.openweathermap.org/data/2.5/weather?q=shirpur,IN&appid=564c042ab5595b518fe246f72f0f0e34&units=metric";

// ThingSpeak: Channels > New Channel > enable Field 1-4 > copy the "Write API Key" from the API Keys tab
const char* TS_API_KEY = "PASTE_YOUR_THINGSPEAK_WRITE_KEY";
// --------------------

const uint8_t* FONTS[11] = { Mono5x7, SystemFont5x7, DejaVuSans9, DejaVuSansItalic9, DejaVuSansBold9,
  Corsiva_12, Droid_Sans_12, Arial14, Arial_bold_14, Arial_Black_16, Droid_Sans_16 };
const char* LABELS[4] = { "TMP", "HUM", "MAX", "MIN" };

DMDESP Disp(8, 1);
const uint8_t* labelFont;
const uint8_t* valueFont;
int panelW;
const int PANEL_H = 16;
const unsigned long INTERVAL = 60000UL;
unsigned long lastFetch = 0;
bool firstReading = true, needsRedraw = false;
float curT, maxT, minT;
int hum;

bool fetchWeather() {
  bool ok = false;
  lastFetch = millis();
  if (WiFi.status() != WL_CONNECTED) return false;
  WiFiClient client;
  HTTPClient http;
  http.begin(client, OWM_URL);
  int code = http.GET();
  if (code == 200) {
    StaticJsonDocument<1024> doc;
    if (!deserializeJson(doc, http.getString())) {
      curT = doc["main"]["temp"];
      hum = doc["main"]["humidity"];
      if (firstReading) { maxT = minT = curT; firstReading = false; }
      else { maxT = max(maxT, curT); minT = min(minT, curT); }
      long age = time(nullptr) - (long)doc["dt"];
      Serial.printf("Cur:%.1f Hum:%d Max:%.1f Min:%.1f | data %ld sec old\n", curT, hum, maxT, minT, age);
      ok = true;
    } else Serial.println("JSON parse failed");
  } else Serial.printf("HTTP GET failed: %d\n", code);
  http.end();
  return ok;
}

// Sends the latest reading to ThingSpeak (field1=temp, field2=humidity, field3=max, field4=min)
void sendToThingSpeak() {
  if (WiFi.status() != WL_CONNECTED) return;
  WiFiClient client;
  HTTPClient http;
  String url = String("http://api.thingspeak.com/update?api_key=") + TS_API_KEY +
               "&field1=" + String(curT, 1) + "&field2=" + String(hum) +
               "&field3=" + String(maxT, 1) + "&field4=" + String(minT, 1);
  http.begin(client, url);
  int code = http.GET();
  String body = http.getString();   // entry number, or "0" if ThingSpeak rejected it
  Serial.printf("ThingSpeak: HTTP %d, entry %s\n", code, body.c_str());
  http.end();
}

void drawText(const uint8_t* font, int x, const char* s) {
  Disp.setFont(font);
  Disp.drawString(x + 1, max(0, (PANEL_H - (int)Disp.getTextHeight()) / 2), s);
}

void drawZone(int z, const char* value) {
  int x = z * 2 * panelW;
  drawText(labelFont, x, LABELS[z]);
  drawText(valueFont, x + panelW, value);
}

void drawAllZones() {
  char b[12];
  Disp.clearScreen();
  snprintf(b, sizeof(b), "%.1fC", curT); drawZone(0, b);
  snprintf(b, sizeof(b), "%d%%", hum);   drawZone(1, b);
  snprintf(b, sizeof(b), "%.1fC", maxT); drawZone(2, b);
  snprintf(b, sizeof(b), "%.1fC", minT); drawZone(3, b);
}

void setup() {
  Serial.begin(115200);
  labelFont = FONTS[constrain(LABEL_SIZE_LEVEL, 1, 11) - 1];
  valueFont = FONTS[constrain(VALUE_SIZE_LEVEL, 1, 11) - 1];

  Disp.start();
  Disp.setBrightness(map(constrain(BRIGHTNESS_LEVEL, 1, 20), 1, 20, 12, 255));
  panelW = Disp.getWidth() / 8;

  Disp.setFont(labelFont);   // label width check
  for (int i = 0; i < 4; i++)
    if (Disp.getTextWidth(LABELS[i]) > panelW) Serial.printf("WARNING: label \"%s\" too wide\n", LABELS[i]);

  Disp.setFont(valueFont);
  Disp.clearScreen();
  Disp.drawString(0, 4, "Connecting...");

  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) { delay(300); Disp.loop(); }

  configTime(19800, 0, "pool.ntp.org", "time.nist.gov");   // IST
  while (time(nullptr) < 100000) delay(300);

  if (fetchWeather()) sendToThingSpeak();
  needsRedraw = true;
}

void loop() {
  Disp.loop();
  if (millis() - lastFetch >= INTERVAL) {
    if (fetchWeather()) sendToThingSpeak();
    needsRedraw = true;
  }
  if (needsRedraw) { drawAllZones(); needsRedraw = false; }
}
