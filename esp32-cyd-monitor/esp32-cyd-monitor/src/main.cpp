/*
 * ESP32 CYD — USB System Monitor
 * ---------------------------------------------------------------
 * Displays CPU / GPU / RAM usage, time, and weather.
 * All data comes from the host computer over USB serial as one
 * JSON line per update (see host/monitor.py). This board does NOT
 * connect to WiFi itself — the host does the work and just feeds
 * the numbers over the cable that's already plugged in.
 *
 * Expected JSON line (newline-terminated), e.g.:
 * {"cpu":42,"ram":63,"gpu":18,"time":"14:07","date":"Sun Jul 19",
 *  "temp":24,"weather":"Cloudy"}
 */

#include <TFT_eSPI.h>
#include <ArduinoJson.h>

TFT_eSPI tft = TFT_eSPI();

// ---- Layout constants (landscape, 320x240) ----
#define SCREEN_W 320
#define SCREEN_H 240

#define COL_BG      TFT_BLACK
#define COL_TEXT    TFT_WHITE
#define COL_DIM     0x7BEF   // grey
#define COL_CPU     TFT_CYAN
#define COL_RAM     TFT_GREENYELLOW
#define COL_GPU     TFT_ORANGE
#define COL_ACCENT  TFT_YELLOW

struct Metrics {
  int cpu = -1;
  int ram = -1;
  int gpu = -1;
  String time = "--:--";
  String date = "";
  int temp = -999;
  String weather = "";
};

Metrics current;
Metrics lastDrawn;
unsigned long lastDataMillis = 0;
bool everConnected = false;

String serialBuffer;

void drawStaticLayout() {
  tft.fillScreen(COL_BG);
  tft.setTextDatum(TL_DATUM);

  // Title bar
  tft.setTextColor(COL_ACCENT, COL_BG);
  tft.setTextFont(2);
  tft.drawString("SYSTEM MONITOR", 8, 6);
  tft.drawFastHLine(0, 24, SCREEN_W, COL_DIM);

  // Bar labels
  tft.setTextColor(COL_TEXT, COL_BG);
  tft.drawString("CPU", 8, 92);
  tft.drawString("RAM", 8, 132);
  tft.drawString("GPU", 8, 172);

  // Weather box divider
  tft.drawFastVLine(214, 30, 210, COL_DIM);
}

void drawBar(int x, int y, int w, int h, int pct, uint16_t color) {
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  tft.drawRect(x, y, w, h, COL_DIM);
  int fillW = (w - 4) * pct / 100;
  tft.fillRect(x + 2, y + 2, w - 4, h - 4, COL_BG);
  tft.fillRect(x + 2, y + 2, fillW, h - 4, color);
}

void drawPercentLabel(int x, int y, int pct, uint16_t color) {
  tft.fillRect(x, y, 45, 16, COL_BG);
  tft.setTextColor(color, COL_BG);
  tft.setTextFont(2);
  if (pct < 0) {
    tft.drawString("--", x, y);
  } else {
    tft.drawString(String(pct) + "%", x, y);
  }
}

void drawClock() {
  if (current.time == lastDrawn.time && current.date == lastDrawn.date) return;
  tft.fillRect(0, 30, 210, 40, COL_BG);
  tft.setTextColor(COL_TEXT, COL_BG);
  tft.setTextFont(7);
  tft.drawString(current.time, 8, 30);
  tft.setTextFont(2);
  tft.setTextColor(COL_DIM, COL_BG);
  tft.drawString(current.date, 10, 68);
}

void drawWeather() {
  if (current.temp == lastDrawn.temp && current.weather == lastDrawn.weather) return;
  tft.fillRect(220, 30, SCREEN_W - 220, 90, COL_BG);
  tft.setTextColor(COL_ACCENT, COL_BG);
  tft.setTextFont(4);
  String tempStr = (current.temp == -999) ? "--" : (String(current.temp) + "C");
  tft.drawString(tempStr, 224, 34);
  tft.setTextColor(COL_TEXT, COL_BG);
  tft.setTextFont(2);
  tft.drawString(current.weather.length() ? current.weather : "No data", 224, 66);
}

void drawBars() {
  drawBar(60, 82, 190, 22, current.cpu, COL_CPU);
  drawPercentLabel(255, 88, current.cpu, COL_CPU);

  drawBar(60, 122, 190, 22, current.ram, COL_RAM);
  drawPercentLabel(255, 128, current.ram, COL_RAM);

  drawBar(60, 162, 190, 22, current.gpu, COL_GPU);
  drawPercentLabel(255, 168, current.gpu, COL_GPU);
}

void drawStatusLine() {
  tft.fillRect(0, 210, SCREEN_W, 30, COL_BG);
  tft.setTextFont(1);
  unsigned long since = millis() - lastDataMillis;
  if (!everConnected) {
    tft.setTextColor(TFT_RED, COL_BG);
    tft.drawString("Waiting for host connection...", 8, 216);
  } else if (since > 8000) {
    tft.setTextColor(TFT_RED, COL_BG);
    tft.drawString("Host disconnected (last update " + String(since / 1000) + "s ago)", 8, 216);
  } else {
    tft.setTextColor(COL_DIM, COL_BG);
    tft.drawString("Connected", 8, 216);
  }
}

void applyMetrics() {
  drawClock();
  drawWeather();
  drawBars();
  lastDrawn = current;
}

bool parseLine(const String &line) {
  StaticJsonDocument<256> doc;
  DeserializationError err = deserializeJson(doc, line);
  if (err) return false;

  if (doc.containsKey("cpu"))     current.cpu = doc["cpu"].as<int>();
  if (doc.containsKey("ram"))     current.ram = doc["ram"].as<int>();
  if (doc.containsKey("gpu"))     current.gpu = doc["gpu"].as<int>();
  if (doc.containsKey("time"))    current.time = doc["time"].as<String>();
  if (doc.containsKey("date"))    current.date = doc["date"].as<String>();
  if (doc.containsKey("temp"))    current.temp = doc["temp"].as<int>();
  if (doc.containsKey("weather")) current.weather = doc["weather"].as<String>();
  return true;
}

void setup() {
  Serial.begin(115200);
  Serial.setTimeout(50);

  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);

  tft.init();
  tft.setRotation(1); // landscape, USB on the left
  drawStaticLayout();
  drawStatusLine();
}

void loop() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n') {
      if (serialBuffer.length() > 0) {
        if (parseLine(serialBuffer)) {
          lastDataMillis = millis();
          everConnected = true;
          applyMetrics();
        }
      }
      serialBuffer = "";
    } else if (c != '\r') {
      serialBuffer += c;
      if (serialBuffer.length() > 400) serialBuffer = ""; // safety
    }
  }

  static unsigned long lastStatusUpdate = 0;
  if (millis() - lastStatusUpdate > 1000) {
    drawStatusLine();
    lastStatusUpdate = millis();
  }
}
