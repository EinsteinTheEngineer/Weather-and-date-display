
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <SPI.h>
#include <Wire.h>
#include <time.h>

#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <Adafruit_BMP280.h>

// ==========================================
// WIFI CONFIGURATION
// ==========================================

const char* WIFI_SSID = "YOUR_WIFI_NAME";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";

// Dublin, Ohio
const float LATITUDE = 40.10;
const float LONGITUDE = -83.12;

// Eastern Time with automatic daylight saving
const char* TIMEZONE = "EST5EDT,M3.2.0/2,M11.1.0/2";

// ==========================================
// ESP32-S3-ZERO GPIO
// ==========================================

// TFT DISPLAY
#define TFT_MOSI 11
#define TFT_SCLK 12
#define TFT_CS   10
#define TFT_DC   9
#define TFT_RST  8
#define TFT_BL   7

// BMP280
#define BMP_SDA 5
#define BMP_SCL 6

// ==========================================
// HARDWARE OBJECTS
// ==========================================

Adafruit_ST7735 tft(
  TFT_CS,
  TFT_DC,
  TFT_RST
);

Adafruit_BMP280 bmp;

// ==========================================
// COLORS
// ==========================================

#define COLOR_BACKGROUND 0x0861
#define COLOR_ACCENT     0x07FF
#define COLOR_TEXT       ST77XX_WHITE
#define COLOR_TEMP       ST77XX_YELLOW
#define COLOR_SECONDARY  0xBDF7
#define COLOR_GREEN      ST77XX_GREEN

// ==========================================
// WEATHER DATA
// ==========================================

float outdoorTemp = 0;
float outdoorHumidity = 0;
float outdoorWind = 0;
float outdoorPressure = 0;

float localPressure = 0;
float localTemp = 0;

int currentWeatherCode = 0;

String forecastDates[7];

float forecastHigh[7];
float forecastLow[7];

int forecastCodes[7];

bool weatherAvailable = false;
bool bmpAvailable = false;
bool timeAvailable = false;

String connectionStatus = "Starting";

// ==========================================
// UPDATE TIMERS
// ==========================================

unsigned long lastWeatherUpdate = 0;
unsigned long lastPressureUpdate = 0;
unsigned long lastWiFiAttempt = 0;

const unsigned long WEATHER_INTERVAL = 900000;
const unsigned long PRESSURE_INTERVAL = 30000;
const unsigned long WIFI_INTERVAL = 10000;

// ==========================================
// WEATHER DESCRIPTIONS
// ==========================================

String weatherDescription(int code) {

  if (code == 0) return "Clear";
  if (code <= 2) return "Partly Cloudy";
  if (code == 3) return "Cloudy";
  if (code <= 48) return "Fog";
  if (code <= 57) return "Drizzle";
  if (code <= 67) return "Rain";
  if (code <= 77) return "Snow";
  if (code <= 82) return "Showers";
  if (code <= 86) return "Snow";
  if (code <= 99) return "Storm";

  return "Unknown";
}

String shortWeather(int code) {

  if (code == 0) return "Clear";
  if (code <= 2) return "Partly";
  if (code == 3) return "Cloudy";
  if (code <= 48) return "Fog";
  if (code <= 57) return "Drizzle";
  if (code <= 67) return "Rain";
  if (code <= 77) return "Snow";
  if (code <= 82) return "Showers";
  if (code <= 86) return "Snow";
  if (code <= 99) return "Storm";

  return "Unknown";
}

// ==========================================
// WIFI CONNECTION
// ==========================================

void connectWiFi() {

  if (WiFi.status() == WL_CONNECTED) {
    connectionStatus = "Online";
    return;
  }

  connectionStatus = "Connecting";

  Serial.println("Connecting to WiFi...");

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  int attempts = 0;

  while (
    WiFi.status() != WL_CONNECTED &&
    attempts < 20
  ) {

    delay(500);
    Serial.print(".");

    attempts++;
  }

  if (WiFi.status() == WL_CONNECTED) {

    Serial.println("\nWiFi connected!");

    Serial.println(WiFi.localIP());

    connectionStatus = "Online";

  } else {

    Serial.println("\nWiFi connection failed.");

    connectionStatus = "Offline";
  }
}

// ==========================================
// TIME SYNCHRONIZATION
// ==========================================

void setupTime() {

  configTzTime(
    TIMEZONE,
    "pool.ntp.org",
    "time.nist.gov"
  );

  Serial.println("Synchronizing time...");
}

// ==========================================
// GET WEATHER DATA
// ==========================================

bool getWeather() {

  if (WiFi.status() != WL_CONNECTED) {
    return false;
  }

  String url =
    "https://api.open-meteo.com/v1/forecast?"
    "latitude=" + String(LATITUDE, 4) +
    "&longitude=" + String(LONGITUDE, 4) +
    "&current=temperature_2m,"
    "relative_humidity_2m,"
    "weather_code,"
    "pressure_msl,"
    "wind_speed_10m"
    "&daily=weather_code,"
    "temperature_2m_max,"
    "temperature_2m_min"
    "&temperature_unit=fahrenheit"
    "&wind_speed_unit=mph"
    "&forecast_days=7"
    "&timezone=auto";

  WiFiClientSecure client;

  client.setInsecure();

  HTTPClient http;

  http.setTimeout(15000);

  Serial.println("Requesting weather...");

  if (!http.begin(client, url)) {
    return false;
  }

  int responseCode = http.GET();

  if (responseCode != HTTP_CODE_OK) {

    Serial.printf(
      "Weather HTTP error: %d\n",
      responseCode
    );

    http.end();

    return false;
  }

  String payload = http.getString();

  http.end();

  DynamicJsonDocument doc(12000);

  DeserializationError error =
    deserializeJson(doc, payload);

  if (error) {

    Serial.println("JSON parsing failed.");

    return false;
  }

  JsonObject current = doc["current"];

  if (current.isNull()) {
    return false;
  }

  outdoorTemp =
    current["temperature_2m"].as<float>();

  outdoorHumidity =
    current["relative_humidity_2m"].as<float>();

  outdoorWind =
    current["wind_speed_10m"].as<float>();

  outdoorPressure =
    current["pressure_msl"].as<float>();

  currentWeatherCode =
    current["weather_code"].as<int>();

  JsonObject daily = doc["daily"];

  JsonArray dates = daily["time"];
  JsonArray highs = daily["temperature_2m_max"];
  JsonArray lows = daily["temperature_2m_min"];
  JsonArray codes = daily["weather_code"];

  if (
    dates.size() < 7 ||
    highs.size() < 7 ||
    lows.size() < 7 ||
    codes.size() < 7
  ) {
    return false;
  }

  for (int i = 0; i < 7; i++) {

    forecastDates[i] =
      dates[i].as<String>();

    forecastHigh[i] =
      highs[i].as<float>();

    forecastLow[i] =
      lows[i].as<float>();

    forecastCodes[i] =
      codes[i].as<int>();
  }

  weatherAvailable = true;

  Serial.println("Weather updated!");

  Serial.printf(
    "Outdoor temperature: %.1f F\n",
    outdoorTemp
  );

  return true;
}

// ==========================================
// READ BMP280
// ==========================================

void readPressure() {

  if (!bmpAvailable) {
    return;
  }

  localPressure =
    bmp.readPressure() / 100.0;

  localTemp =
    bmp.readTemperature();

  Serial.printf(
    "BMP280 pressure: %.2f hPa\n",
    localPressure
  );

  Serial.printf(
    "BMP280 temperature: %.2f C\n",
    localTemp
  );
}

// ==========================================
// DRAW HEADER
// ==========================================

void drawHeader() {

  struct tm timeInfo;

  tft.fillRect(
    0, 0, 128, 31,
    COLOR_BACKGROUND
  );

  if (getLocalTime(&timeInfo, 10)) {

    timeAvailable = true;

    char timeBuffer[12];
    char dateBuffer[20];

    strftime(
      timeBuffer,
      sizeof(timeBuffer),
      "%I:%M %p",
      &timeInfo
    );

    strftime(
      dateBuffer,
      sizeof(dateBuffer),
      "%a %b %d",
      &timeInfo
    );

    tft.setTextColor(COLOR_TEXT);
    tft.setTextSize(1);

    tft.setCursor(5, 4);
    tft.print(timeBuffer);

    tft.setTextColor(COLOR_SECONDARY);

    tft.setCursor(5, 19);
    tft.print(dateBuffer);

  } else {

    timeAvailable = false;

    tft.setTextColor(ST77XX_WHITE);
    tft.setCursor(5, 5);

    tft.print("Waiting for time");
  }

  tft.drawFastHLine(
    0, 31, 128,
    COLOR_ACCENT
  );
}

// ==========================================
// DRAW CURRENT WEATHER
// ==========================================

void drawCurrentWeather() {

  tft.fillRect(
    0, 33, 128, 43,
    COLOR_BACKGROUND
  );

  tft.setTextColor(COLOR_TEMP);
  tft.setTextSize(2);
  tft.setCursor(5, 37);

  if (weatherAvailable) {

    tft.print(outdoorTemp, 1);
    tft.print("F");

  } else {

    tft.print("--.-F");
  }

  tft.setTextSize(1);
  tft.setTextColor(COLOR_TEXT);

  tft.setCursor(5, 59);

  if (weatherAvailable) {
    tft.print(weatherDescription(currentWeatherCode));
  } else {
    tft.print("Weather unavailable");
  }
}

// ==========================================
// DRAW PRESSURE
// ==========================================

void drawPressure() {

  tft.fillRect(
    0, 78, 128, 19,
    COLOR_BACKGROUND
  );

  tft.setTextSize(1);
  tft.setTextColor(COLOR_ACCENT);

  tft.setCursor(5, 81);
  tft.print("BAROMETER:");

  tft.setTextColor(COLOR_TEXT);
  tft.setCursor(75, 81);

  if (bmpAvailable) {

    tft.print(localPressure, 1);
    tft.print(" hPa");

  } else {

    tft.print("ERROR");
  }
}

// ==========================================
// DRAW FORECAST
// ==========================================

void drawForecast() {

  tft.fillRect(
    0, 99, 128, 61,
    COLOR_BACKGROUND
  );

  tft.setTextColor(COLOR_ACCENT);
  tft.setTextSize(1);

  tft.setCursor(5, 100);
  tft.print("7-DAY FORECAST");

  tft.drawFastHLine(
    5, 111, 118,
    COLOR_SECONDARY
  );

  for (int i = 0; i < 7; i++) {

    int y = 114 + (i * 6);

    tft.setTextColor(COLOR_TEXT);

    tft.setCursor(5, y);

    if (!weatherAvailable) {

      tft.print("Waiting for data");
      break;
    }

    String date = forecastDates[i].substring(5);

    tft.print(date);

    tft.setTextColor(COLOR_SECONDARY);
    tft.setCursor(42, y);

    tft.print(shortWeather(forecastCodes[i]));

    tft.setTextColor(ST77XX_YELLOW);
    tft.setCursor(91, y);

    tft.print(forecastHigh[i], 0);

    tft.setTextColor(COLOR_TEXT);
    tft.print("/");

    tft.print(forecastLow[i], 0);
  }
}

// ==========================================
// COMPLETE DISPLAY UPDATE
// ==========================================

void updateDisplay() {

  drawHeader();

  drawCurrentWeather();

  drawPressure();

  drawForecast();
}

// ==========================================
// SETUP
// ==========================================

void setup() {

  Serial.begin(115200);

  // Display backlight
  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);

  // SPI
  SPI.begin(
    TFT_SCLK,
    -1,
    TFT_MOSI,
    TFT_CS
  );

  // Initialize ST7735
  tft.initR(INITR_BLACKTAB);

  tft.setRotation(0);

  tft.fillScreen(COLOR_BACKGROUND);

  // I2C
  Wire.begin(
    BMP_SDA,
    BMP_SCL
  );

  // BMP280 initialization
  bmpAvailable = bmp.begin(
    0x76,
    &Wire
  );

  if (bmpAvailable) {

    Serial.println("BMP280 detected!");

    bmp.setSampling(
      Adafruit_BMP280::MODE_NORMAL,
      Adafruit_BMP280::SAMPLING_X2,
      Adafruit_BMP280::SAMPLING_X16,
      Adafruit_BMP280::FILTER_X16,
      Adafruit_BMP280::STANDBY_MS_500
    );

  } else {

    Serial.println("BMP280 not detected!");
  }

  // Connect WiFi
  connectWiFi();

  // Synchronize time
  if (WiFi.status() == WL_CONNECTED) {

    setupTime();

    getWeather();
  }

  // Initial sensor reading
  readPressure();

  // Initial display
  updateDisplay();

  lastWeatherUpdate = millis();
  lastPressureUpdate = millis();
  lastWiFiAttempt = millis();
}

// ==========================================
// MAIN LOOP
// ==========================================

void loop() {

  unsigned long currentMillis = millis();

  // Reconnect WiFi
  if (
    WiFi.status() != WL_CONNECTED &&
    currentMillis - lastWiFiAttempt >= WIFI_INTERVAL
  ) {

    lastWiFiAttempt = currentMillis;

    connectWiFi();

    if (WiFi.status() == WL_CONNECTED) {

      setupTime();

      getWeather();

      lastWeatherUpdate = millis();
    }
  }

  // Weather update
  if (
    currentMillis - lastWeatherUpdate >=
    WEATHER_INTERVAL
  ) {

    if (WiFi.status() == WL_CONNECTED) {

      if (getWeather()) {
        Serial.println("Weather refresh successful.");
      }

    }

    lastWeatherUpdate = currentMillis;

    updateDisplay();
  }

  // Pressure update
  if (
    currentMillis - lastPressureUpdate >=
    PRESSURE_INTERVAL
  ) {

    readPressure();

    lastPressureUpdate = currentMillis;

    updateDisplay();
  }

  // Clock update
  static int previousMinute = -1;

  struct tm timeInfo;

  if (getLocalTime(&timeInfo, 10)) {

    if (timeInfo.tm_min != previousMinute) {

      previousMinute = timeInfo.tm_min;

      drawHeader();
    }
  }

  delay(100);
}
