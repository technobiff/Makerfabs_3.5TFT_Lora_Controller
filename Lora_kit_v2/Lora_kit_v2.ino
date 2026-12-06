// LoRa soil moisture gateway for the Makerfabs ESP32 3.5" TFT LoRa kit
//
// Listens for Makerfabs LoRa soil sensors and 4-channel relay boxes (or MOSFET drivers), shows them on
// the touch screen, and serves the readings over Wi-Fi:
//   http://<gateway>/metrics   Prometheus text format
//   http://<gateway>/          JSON
//
// The sketch is split over several tabs:
//   config.ino  config.txt on the SD card
//   radio.ino   LoRa packets from sensors and relays
//   web.ino     HTTP server
//   ui.ino      drawing helpers, header and navigation bar
//   pages.ino   the screens
//   saver.ino   screen saver after 20 minutes without a touch

#include <SPI.h>
#include <LovyanGFX.hpp>
#include <RadioLib.h>
#include <WiFi.h>
#include <time.h>
#include <esp_timer.h>
#include <ArduinoJson.h>

#include "app.h"
#include "makerfabs_pin.h"
#include "log_save.h"
#include "touch.h"
#include "screen.hpp"
#include "Lora.h"
#include "LoraNode.h"
#include "SoilSensor.hpp"

#define TRUE 1
#define FALSE 0

// Fonts, with the height of a capital letter in pixels
#define F_SMALL   (&fonts::DejaVu12)            // 9
#define F_BODY    (&fonts::FreeSans9pt7b)       // 13
#define F_BODY_B  (&fonts::FreeSansBold9pt7b)   // 13
#define F_VALUE   (&fonts::FreeSans12pt7b)      // 17
#define F_TITLE   (&fonts::FreeSansBold12pt7b)  // 17
#define F_BIG     (&fonts::FreeSansBold18pt7b)  // 25
#define F_HUGE    (&fonts::FreeSansBold24pt7b)  // 33

// Text is positioned by its baseline
#define TX_L textdatum_t::baseline_left
#define TX_C textdatum_t::baseline_center
#define TX_R textdatum_t::baseline_right

#define CONFIG_FILE "/config.txt"
#define CONFIG_TMP  "/config.tmp"   // new config.txt while it's being saved
#define CONFIG_OLD  "/config.old"   // previous config.txt while it's being replaced
#define CONFIG_BAD  "/config.bad"   // copy of a config.txt that couldn't be read
#define RELAY_FILE  "/mos.txt"      // relay IDs from older firmware, imported once
#define SOIL_LOG    "/lora_log_soil.txt"
#define RELAY_LOG   "/lora_log.txt"

struct Config {
  char title[40];
  char ssid[33];
  char pwd[65];
  char hostname[32];
  bool staticIp;
  IPAddress ip;
  IPAddress gateway;
  IPAddress subnet;
  IPAddress dns;
  const char *ntpServer = "pool.ntp.org";
  int16_t timezone = 8;   // Hours from UTC (Perth)
  uint16_t saverMin = 20; // Minutes without a touch before the screen saver starts (0 = never)
  uint8_t touchThreshold = 0; // Touch controller threshold, lower is more sensitive (0 = its default)
} config;

bool config_loaded = false;   // config.txt was read successfully
String config_error = "";     // Why it couldn't be read, shown on the Settings page

//HTTP Server
WiFiServer server(80);
bool server_started = false;
bool ntp_started = false;
bool wifi_was_up = false;
unsigned long wifi_last_attempt = 0;

//Screen. Drawing code uses `tft`, which normally means the panel; for screenshots
//it's pointed at an off-screen buffer instead (the panel can't be read back).
static LGFX lcd;
static LGFX_Sprite sprite(&lcd);
LovyanGFX *scr = &lcd;
#define tft (*scr)
bool sprite_ok = false;

//Lora
SPIClass SPI_Lora = SPIClass(HSPI);
SX1276 radio = new Module(LORA_CS, LORA_DIO0, LORA_RST, LORA_DIO1, SPI_Lora, SPISettings());
Lora lora(&radio);

//Soil sensors and relay boxes
SoilNodes soilNodes;
RelayDevice relays[MAX_RELAYS];
int relay_count = 0;

//LoRa statistics
uint32_t lora_packets = 0;
uint32_t lora_crc_errors = 0;
uint32_t lora_unknown_packets = 0;
uint32_t lora_last_packet_s = 0;
bool lora_heard = false;

//Relay query in progress
int relay_waiting = -1;              // Index of the relay we're waiting on, or -1
unsigned long relay_wait_until = 0;
bool relay_no_reply = false;         // The last query timed out
unsigned long relay_next_query = 0;  // When relay_service() should query again (0 = not scheduled)
int relay_query_index = 0;

//Sensors heard on the air that aren't registered, offered on the Add screen
int unknown_ids[UNKNOWN_IDS];
int unknown_count = 0;

//Clock
struct tm timeinfo;
String global_time = "--:--";
bool time_valid = false;
unsigned long clock_runtime = 0;

//Screen state
PageId page = PG_SENSORS;
bool header_full = true;          // Header shows Wi-Fi and LoRa status, not just the clock
int detail_index = 0;             // Sensor on the detail page
int relay_sel = 0;                // Relay box on the Relays page
KeypadPurpose kp_purpose = KP_SOIL;
String kp_digits = "";
PageId kp_return = PG_SENSORS;
ConfirmKind confirm_kind = CF_REMOVE_ALL;
int confirm_index = 0;
PageId confirm_return = PG_SETTINGS;
bool saver_on = false;              // The screen saver is showing instead of the page
unsigned long saver_last_touch = 0; // millis() of the last touch
bool tap_debug = false;             // "taps": mark and log where each tap lands
int calib_step = -1;                // "calib": the cross being tapped, or -1 when not calibrating

//What needs redrawing
uint16_t sensor_dirty = 0;   // One bit per sensor
bool header_dirty = false;
bool relay_dirty = false;

//Demo mode fills the screens with sample sensors for checking layouts.
//It's only started from the serial port and is never saved to config.txt.
bool demo_mode = false;
uint32_t now_offset = 0;

// Seconds since boot; doesn't wrap like millis()
uint32_t now_s()
{
  return (uint32_t)(esp_timer_get_time() / 1000000ULL) + now_offset;
}

void setup()
{
  //Enable serial communications
  Serial.begin(115200);
  Serial.println();
  Serial.println(F("LoRa soil gateway " FW_VERSION));

  //Setup LCD and SD Card Reader Hardware
  pinMode(LCD_CS, OUTPUT);
  pinMode(SD_CS, OUTPUT);

  //Enable Lora addon card
  SPI.begin(SPI_SCK, SPI_MISO, SPI_MOSI);
  SPI_Lora.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_CS);

  //SD(SPI) init
  SD_init();

  //TFT(SPI) init
  lcd.init();
  lcd.begin();
  lcd.setRotation(SCREEN_ROTATION);
  lcd.fillScreen(C_BG);

  //Touch(I2C) init
  touch_init();
  boot_message("Starting up");

  //Read configuration files
  load_config(CONFIG_FILE);
  if (config.touchThreshold)
  {
    ft6236_set_threshold(config.touchThreshold);
    ft6236_print_settings();
  }

  //Lora init must after HSPI init
  if (!lora.init()) boot_message("LoRa module not responding");

  //Connects in the background
  wifi_begin();

  //Display Welcome, still listening for packets
  print_img(SD, "/logo.bmp", 480, 320);
  unsigned long splash = millis();
  while (millis() - splash < 2500) service();

  //Sensor cards are drawn off-screen first so they update without flicker
  sprite.setColorDepth(16);
  sprite_ok = sprite.createSprite(CARD_W, CARD_H) != nullptr;
  if (!sprite_ok) Serial.println(F("Not enough memory for the card sprite"));

  page_show(PG_SENSORS);
  saver_last_touch = millis();
}

void loop()
{
  service();

  int x, y;
  if (calib_step >= 0) calib_poll();
  else
  {
    if (read_tap(x, y))
    {
      saver_last_touch = millis();
      //The touch that wakes the screen doesn't press anything
      if (saver_on) saver_wake();
      else page_tap(x, y);
      if (tap_debug) mark_tap(x, y);
    }

    if (saver_on) saver_update();
    else
    {
      page_update();
      if (saver_due()) saver_start();
    }
  }
  serial_commands();
  delay(5);
}

// Everything that has to keep running whichever screen is showing
void service()
{
  String packet;
  bool crc_error;
  if (lora.poll(packet, crc_error)) handle_packet(packet);
  else if (crc_error) lora_crc_errors++;

  wifi_service();
  web_poll();
  clock_service();
  relay_service();
}

void wifi_begin()
{
  if (config.ssid[0] == '\0')
  {
    Serial.println(F("No Wifi configured"));
    return;
  }

  Serial.printf("Connecting to Wi-Fi \"%s\"\n", config.ssid);
  WiFi.setHostname(config.hostname);
  WiFi.mode(WIFI_STA);
  if (config.staticIp) WiFi.config(config.ip, config.gateway, config.subnet, config.dns);
  WiFi.setAutoReconnect(true);
  WiFi.begin(config.ssid, config.pwd);
  wifi_last_attempt = millis();
}

void wifi_service()
{
  if (config.ssid[0] == '\0') return;

  bool up = WiFi.status() == WL_CONNECTED;
  if (up != wifi_was_up)
  {
    wifi_was_up = up;
    header_dirty = true;
    if (up)
    {
      Serial.print(F("WiFi connected, IP address: "));
      Serial.println(WiFi.localIP());
      Serial.printf("Prometheus target: %s:80, path /metrics\n", WiFi.localIP().toString().c_str());

      //Answer HTTP requests promptly instead of saving power between beacons
      WiFi.setSleep(false);
      if (!server_started)
      {
        server.begin();
        server_started = true;
      }
      if (!ntp_started)
      {
        configTime(config.timezone * 3600L, 0, config.ntpServer);
        ntp_started = true;
      }
    }
    else
    {
      Serial.println(F("WiFi disconnected"));
      wifi_last_attempt = millis();
    }
  }

  //Start over if the connection hasn't come back on its own
  if (!up && millis() - wifi_last_attempt > 60000)
  {
    Serial.println(F("Retrying Wi-Fi"));
    WiFi.disconnect();
    WiFi.begin(config.ssid, config.pwd);
    wifi_last_attempt = millis();
  }
}

void clock_service()
{
  if (millis() - clock_runtime < 1000) return;
  clock_runtime = millis();

  //Zero timeout: don't wait for NTP if the time isn't known yet
  if (!getLocalTime(&timeinfo, 0)) return;
  time_valid = true;

  char time_str[8];
  snprintf(time_str, sizeof(time_str), "%02d:%02d", timeinfo.tm_hour, timeinfo.tm_min);
  if (global_time != time_str)
  {
    global_time = time_str;
    header_dirty = true;
  }
}

//Display a 24-bit BMP from the SD card
int print_img(fs::FS &fs, String filename, int x, int y)
{
  File f = fs.open(filename, "r");
  if (!f)
  {
    Serial.println("Failed to open file for reading");
    return 0;
  }

  int X = x;
  int Y = y;
  uint8_t RGB[3 * X];
  for (int row = 0; row < Y; row++)
  {
    //BMP rows are stored bottom to top
    f.seek(54 + 3 * X * row);
    f.read(RGB, 3 * X);
    tft.pushImage(0, Y - 1 - row, X, 1, (lgfx::rgb888_t *)RGB);
  }

  f.close();
  return 0;
}

// Serial commands for checking the screens without touching them:
//   p0..p5  show the sensors, detail, relays, settings, keypad or confirm page
//   shot    send the screen as raw RGB565 (see tools/screenshot.py)
//   demo    replace the devices with sample data until the next restart
//   type N  enter digits on the keypad page
//   metrics print what /metrics would return
//   saver   start the screen saver now; "saver N" sets its timeout to N minutes until restart
//   wake    leave the screen saver
//   touch   print the touch controller settings; "touch N" sets its threshold until restart
//   taps    toggle the tap check: each tap is marked on screen and logged with the raw touch data
//   calib   calibrate the touch screen by tapping nine crosses; "calib reset" goes back to no calibration
void serial_commands()
{
  static String line;
  while (Serial.available())
  {
    char c = Serial.read();
    if (c != '\n' && c != '\r')
    {
      if (line.length() < 32) line += c;
      continue;
    }
    if (line.length() == 0) continue;

    //Commands that draw a page wake the screen first
    bool draws = line == "demo" || line.startsWith("type ") || (line.length() == 2 && line[0] == 'p');
    if (draws && saver_on) saver_wake();

    if (line == "shot") send_screenshot();
    else if (line == "saver" && !saver_on) saver_start();
    else if (line.startsWith("saver "))
    {
      config.saverMin = constrain(line.substring(6).toInt(), 0, 1440);
      saver_last_touch = millis();
      Serial.printf("Screen saver after %u min (until restart)\n", config.saverMin);
    }
    else if (line == "wake" && saver_on) saver_wake();
    else if (line == "taps")
    {
      tap_debug = !tap_debug;
      Serial.printf("Tap check %s\n", tap_debug ? "on: each tap is marked in red and logged" : "off");
    }
    else if (line == "calib")
    {
      if (saver_on) saver_wake();
      calib_start();
    }
    else if (line == "calib reset")
    {
      touch_cal_clear();
      Serial.println("Touch calibration cleared: using the plain rotation");
    }
    else if (line == "touch") ft6236_print_settings();
    else if (line.startsWith("touch "))
    {
      ft6236_set_threshold(line.substring(6).toInt());
      ft6236_print_settings();
    }
    else if (line == "demo") start_demo();
    else if (line == "metrics") Serial.print(build_metrics() + "METRICS END\n");
    else if (line == "save") save_config();
    else if (line.startsWith("type ") && page == PG_KEYPAD)
    {
      kp_digits = line.substring(5, 11);
      draw_keypad_entry();
    }
    else if (line.length() == 2 && line[0] == 'p')
    {
      int p = line[1] - '0';
      if (p == PG_DETAIL && soilNodes.count() > 0) page_detail(0);
      else if (p == PG_KEYPAD) page_keypad(KP_SOIL);
      else if (p == PG_CONFIRM && soilNodes.count() > 0) page_confirm(CF_REMOVE_SENSOR, 0, PG_DETAIL);
      else if (p == PG_SENSORS || p == PG_RELAYS || p == PG_SETTINGS) page_show((PageId)p);
    }
    line = "";
  }
}

// Streams the screen over serial: a "SHOT 480 320" line, then 480*320 RGB565
// pixels, big-endian. The page is redrawn into a memory strip 32 rows at a time.
void send_screenshot()
{
  const int W = SCREEN_W, H = SCREEN_H, STRIP = 32;
  uint16_t *buf = (uint16_t *)malloc(W * STRIP * 2);
  if (!buf)
  {
    Serial.println(F("SHOT FAILED: not enough memory"));
    return;
  }

  LGFX_Sprite shot(&lcd);
  shot.setColorDepth(16);
  Serial.printf("\nSHOT %d %d\n", W, H);
  for (int y = 0; y < H; y += STRIP)
  {
    //A full-screen sprite whose memory only exists for rows y..y+STRIP-1;
    //the clip rectangle keeps every drawing call inside those rows
    shot.setBuffer(buf - y * W, W, H, 16);
    shot.setClipRect(0, y, W, STRIP);
    scr = &shot;
    redraw_page();
    scr = &lcd;
    Serial.write((const uint8_t *)buf, W * STRIP * 2);
  }
  shot.deleteSprite();
  free(buf);
  Serial.println();
  Serial.println(F("SHOT END"));
}

// Sample sensors and a relay box with a day of history. Nothing is saved, and the
// IDs (0199xx, 039999) are chosen so they don't match real devices.
void start_demo()
{
  struct Sample { const char *name; int adc; float t; float h; int bat; uint32_t age; };
  static const Sample samples[] = {
    {"Tomatoes", 688, 21.5, 48.0, 1000, 60},
    {"Lettuce", 756, 22.1, 52.0, 960, 300},
    {"Lemon tree", 812, 23.0, 41.0, 720, 120},
    {"Herbs", 632, 20.8, 55.0, 990, 500},
    {"Lawn N", 556, 19.9, 60.0, 1010, 200},
    {"Lawn S", 700, 20.3, 58.0, 940, 700},
    {"Shed bed", 690, 18.0, 63.0, 900, 3 * 3600 + 600},
  };

  demo_mode = true;
  now_offset = 2 * 86400;
  uint32_t now = now_s();

  soilNodes.clear();
  for (int i = 0; i < 7; i++)
  {
    const Sample &s = samples[i];
    int id = 19901 + i;
    soilNodes.addNode(id);
    SoilNode &n = soilNodes.node[i];
    n.setName(s.name);
    //A day of readings every 15 minutes, drying out and watered twice
    for (int k = 96; k >= 0; k--)
    {
      uint32_t at = now - s.age - k * 900;
      int phase = k % 48;
      int adc = s.adc + (phase < 24 ? phase * 3 : (48 - phase) * 3) - 30;
      if (k == 0) adc = s.adc;
      char msg[96];
      snprintf(msg, sizeof(msg), "ID%06d REPLY : SOIL INEDX:%d H:%.1f T:%.1f ADC:%d BAT:%d", id, k, s.h, s.t, adc, s.bat);
      n.parseResponse(msg);
      n.recordReading(at, -88 - i * 3, 7.5f - i);
    }
  }

  relay_count = 0;
  relay_add(39999);
  RelayDevice &r = relays[0];
  strlcpy(r.name, "Garden", sizeof(r.name));
  const char *ch[4] = {"Pump", "Drip line", "Sprinkler", "Lights"};
  for (int c = 0; c < 4; c++)
  {
    strlcpy(r.channel[c], ch[c], CHANNEL_NAME_LEN);
    r.state[c] = r.wanted[c] = (c == 0);
  }
  r.hasReply = true;
  r.lastReplyS = now - 8;

  lora_heard = true;
  lora_last_packet_s = now - 60;
  Serial.println(F("Demo data loaded (not saved). Restart to leave demo mode."));
  page_show(PG_SENSORS);
}
