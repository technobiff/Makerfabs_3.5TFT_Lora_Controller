// Screen saver. After config.saverMin minutes without a touch (20 by default,
// "screenSaver" in config.txt), the page is replaced by a dim clock and a one-line
// summary on black, which moves to a new spot every minute. The backlight on this
// board is wired always on, so black is as dark as the screen can go.
// A touch brings back the Sensors page; that touch doesn't press anything.

static constexpr uint32_t C_SAVER_BG   = 0x000000u;
static constexpr uint32_t C_SAVER_TEXT = 0x475569u;
static constexpr uint32_t C_SAVER_DRY  = 0xB45309u;  // dim amber when a sensor needs water

static String saver_big;             // The time, or the title until the clock is set
static String saver_line;            // Summary of the sensors
static bool saver_alert = false;     // A sensor needs water
static Rect saver_box = {0, 0, 0, 0};
static unsigned long saver_moved = 0;

bool saver_due()
{
  return config.saverMin > 0 && millis() - saver_last_touch >= config.saverMin * 60000UL;
}

void saver_start()
{
  //Leaving the Relays page stops it polling the relay box
  if (page == PG_RELAYS) relay_next_query = 0;
  saver_on = true;
  saver_compose(saver_big, saver_line, saver_alert);
  saver_place();
  redraw_page();
  Serial.println(F("Screen saver on"));
}

void saver_wake()
{
  saver_on = false;
  saver_last_touch = millis();
  page_show(PG_SENSORS);
  Serial.println(F("Screen saver off"));
}

// Moves the block when the clock or the summary changes (each minute), or every
// minute when the time isn't known
void saver_update()
{
  static unsigned long last_check = 0;
  if (millis() - last_check < 1000) return;
  last_check = millis();

  String big, line;
  bool alert;
  saver_compose(big, line, alert);
  bool changed = big != saver_big || line != saver_line || alert != saver_alert;
  if (!changed && (time_valid || millis() - saver_moved < 60000)) return;

  tft.fillRect(saver_box.x, saver_box.y, saver_box.w, saver_box.h, C_SAVER_BG);
  saver_big = big;
  saver_line = line;
  saver_alert = alert;
  saver_place();
  draw_saver_block();
}

void saver_compose(String &big, String &line, bool &alert)
{
  big = time_valid ? global_time : String(config.title);

  int n = soilNodes.count(), dry = 0, offline = 0, waiting = 0;
  uint32_t now = now_s();
  for (int i = 0; i < n; i++)
  {
    SoilNode &s = soilNodes.node[i];
    if (!s.hasData()) waiting++;            // not heard since the gateway started
    else if (s.isStale(now)) offline++;
    else if (s.getStatus() >= ML_DRY) dry++;
  }

  alert = dry > 0;
  if (n == 0) line = "No sensors added";
  else if (dry + offline + waiting == 0) line = n == 1 ? String("Sensor OK") : "All " + String(n) + " sensors OK";
  else
  {
    line = "";
    if (dry) line = String(dry) + (dry == 1 ? " needs water" : " need water");
    if (offline) line += (line.length() ? ", " : "") + String(offline) + " offline";
    if (waiting) line += (line.length() ? ", " : "") + String(waiting) + " not heard yet";
  }
}

static const lgfx::IFont *saver_big_font() { return time_valid ? F_HUGE : F_TITLE; }
static int saver_big_cap() { return time_valid ? 33 : 17; }

// Picks a random spot for the block that keeps it on the screen
void saver_place()
{
  tft.setFont(saver_big_font());
  int w = tft.textWidth(saver_big.c_str());
  tft.setFont(F_BODY);
  w = max(w, (int)tft.textWidth(saver_line.c_str())) + 8;
  int h = saver_big_cap() + 41;

  int max_x = SCREEN_W - 12 - w, max_y = SCREEN_H - 12 - h;
  saver_box.x = max_x > 12 ? random(12, max_x + 1) : 0;
  saver_box.y = max_y > 12 ? random(12, max_y + 1) : 0;
  saver_box.w = w;
  saver_box.h = h;
  saver_moved = millis();
}

void draw_saver_block()
{
  int cx = saver_box.x + saver_box.w / 2;
  int base = saver_box.y + 4 + saver_big_cap();
  text(tft, saver_big_font(), C_SAVER_TEXT, saver_big, cx, base, TX_C);
  text(tft, F_BODY, saver_alert ? C_SAVER_DRY : C_SAVER_TEXT, saver_line, cx, base + 29, TX_C);
}

// The whole saver screen; called by redraw_page(), so screenshots show it too
void draw_saver()
{
  tft.fillScreen(C_SAVER_BG);
  draw_saver_block();
}
