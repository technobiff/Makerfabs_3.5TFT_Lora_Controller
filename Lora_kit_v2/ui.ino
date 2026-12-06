// Drawing helpers: text, icons, header and navigation bar.
// Helpers take a LovyanGFX& so they draw on the screen or on the card sprite.

void text(LovyanGFX &g, const lgfx::IFont *font, uint32_t color, const String &s, int x, int y, textdatum_t datum)
{
  g.setFont(font);
  g.setTextColor(color);
  g.setTextDatum(datum);
  g.drawString(s.c_str(), x, y);
}

// Shortens `s` with ".." until it fits in `max_w` pixels in the current font
String fit(LovyanGFX &g, const String &s, int max_w)
{
  if (g.textWidth(s.c_str()) <= max_w) return s;
  String t = s;
  while (t.length() > 1 && g.textWidth((t + "..").c_str()) > max_w) t.remove(t.length() - 1);
  t.trim();
  return t + "..";
}

// A number followed by a degree sign and an optional suffix ("C"); returns the width.
// align: 0 = x is the left edge, 2 = x is the right edge. cap = font capital height.
int text_degrees(LovyanGFX &g, const lgfx::IFont *font, uint32_t color, const String &num, const char *suffix, int x, int y, int align, int cap)
{
  g.setFont(font);
  int wn = g.textWidth(num.c_str());
  int ws = suffix[0] ? g.textWidth(suffix) : 0;
  int ring = cap >= 15 ? 3 : 2;
  int wdeg = ring * 2 + 3;
  int total = wn + wdeg + ws;
  int sx = align == 2 ? x - total : x;

  g.setTextColor(color);
  g.setTextDatum(TX_L);
  g.drawString(num.c_str(), sx, y);
  int cx = sx + wn + ring + 1;
  int cy = y - cap + ring;
  g.drawCircle(cx, cy, ring, color);
  if (ring >= 3) g.drawCircle(cx, cy, ring - 1, color);
  if (ws) g.drawString(suffix, sx + wn + wdeg, y);
  return total;
}

// A line two pixels thick
void thick_line(LovyanGFX &g, int x0, int y0, int x1, int y1, uint32_t color)
{
  g.drawLine(x0, y0, x1, y1, color);
  g.drawLine(x0 + 1, y0, x1 + 1, y1, color);
  g.drawLine(x0, y0 + 1, x1, y1 + 1, color);
}

// Rounded label; returns its width
int pill(LovyanGFX &g, int x, int y, int h, const char *label, uint32_t bg, uint32_t fg)
{
  g.setFont(F_SMALL);
  int w = g.textWidth(label) + 14;
  g.fillRoundRect(x, y, w, h, h / 2, bg);
  text(g, F_SMALL, fg, label, x + w / 2, y + h / 2 + 5, TX_C);
  return w;
}

void button(LovyanGFX &g, const Rect &r, const char *label, uint32_t bg, uint32_t fg)
{
  g.fillRoundRect(r.x, r.y, r.w, r.h, 8, bg);
  text(g, F_BODY_B, fg, label, r.x + r.w / 2, r.y + r.h / 2 + 7, TX_C);
}

StatusStyle status_style(int status)
{
  switch (status)
  {
    case ML_SOAK: return {0x3B82F6u, 0x1E3A8Au, 0x93C5FDu, "Soaked"};
    case ML_WET:  return {0x06B6D4u, 0x164E63u, 0x67E8F9u, "Wet"};
    case ML_OK:   return {0x22C55Eu, 0x14532Du, 0x86EFACu, "OK"};
    case ML_DRY:  return {0xF59E0Bu, 0x78350Fu, 0xFCD34Du, "Dry"};
    case ML_VDRY: return {0xEF4444u, 0x7F1D1Du, 0xFCA5A5u, "Very dry"};
  }
  return {C_TRACK, C_TRACK, C_MUTED, "No data"};
}

String ago(uint32_t s)
{
  if (s < 10) return "just now";
  if (s < 60) return String(s) + " s ago";
  if (s < 3600) return String(s / 60) + " min ago";
  if (s < 86400) return String(s / 3600) + " h ago";
  return String(s / 86400) + " d ago";
}

String duration_short(uint32_t s)
{
  if (s < 3600) return String(s / 60) + " min";
  if (s < 86400) return String(s / 3600) + " h";
  return String(s / 86400) + " d";
}

String uptime_str(uint32_t s)
{
  if (s < 3600) return String(s / 60) + " min";
  if (s < 86400) return String(s / 3600) + " h " + String((s % 3600) / 60) + " min";
  return String(s / 86400) + " d " + String((s % 86400) / 3600) + " h";
}

// ------------------------------------------------------------------ icons

// Wi-Fi fan centred on cx, with its dot at y
void icon_wifi(LovyanGFX &g, int cx, int y, uint32_t color, bool off)
{
  g.fillCircle(cx, y - 1, 2, color);
  g.fillArc(cx, y, 5, 6, 225, 315, color);
  g.fillArc(cx, y, 9, 10, 225, 315, color);
  if (off)
  {
    thick_line(g, cx - 7, y - 11, cx + 6, y + 1, color);
  }
}

// 17x9 battery with 0-4 bars
void icon_battery(LovyanGFX &g, int x, int y, int bars, uint32_t color)
{
  g.drawRoundRect(x, y, 17, 9, 2, color);
  g.fillRect(x + 17, y + 2, 2, 5, color);
  for (int i = 0; i < bars; i++) g.fillRect(x + 2 + i * 3, y + 2, 2, 5, color);
}

void icon_droplet(LovyanGFX &g, int cx, int cy, uint32_t color)
{
  g.fillCircle(cx, cy + 2, 5, color);
  g.fillTriangle(cx - 5, cy + 1, cx + 5, cy + 1, cx, cy - 8, color);
}

void icon_toggle(LovyanGFX &g, int cx, int cy, uint32_t color)
{
  g.drawRoundRect(cx - 9, cy - 6, 18, 12, 6, color);
  g.drawRoundRect(cx - 8, cy - 5, 16, 10, 5, color);
  g.fillCircle(cx + 3, cy, 3, color);
}

void icon_gear(LovyanGFX &g, int cx, int cy, uint32_t color, uint32_t bg)
{
  for (int k = 0; k < 8; k++) g.fillArc(cx, cy, 5, 8, k * 45 - 13, k * 45 + 13, color);
  g.fillCircle(cx, cy, 6, color);
  g.fillCircle(cx, cy, 2, bg);
}

void icon_plus(LovyanGFX &g, int cx, int cy, int r, uint32_t color)
{
  g.fillRect(cx - r, cy - 1, r * 2 + 1, 3, color);
  g.fillRect(cx - 1, cy - r, 3, r * 2 + 1, color);
}

void icon_chevron_left(LovyanGFX &g, int x, int cy, uint32_t color)
{
  thick_line(g, x + 7, cy - 7, x, cy, color);
  thick_line(g, x, cy, x + 7, cy + 7, color);
}

void icon_close(LovyanGFX &g, int cx, int cy, uint32_t color)
{
  thick_line(g, cx - 6, cy - 6, cx + 6, cy + 6, color);
  thick_line(g, cx + 6, cy - 6, cx - 6, cy + 6, color);
}

void icon_check_circle(LovyanGFX &g, int cx, int cy, uint32_t color)
{
  g.drawCircle(cx, cy, 6, color);
  g.drawLine(cx - 3, cy, cx - 1, cy + 2, color);
  g.drawLine(cx - 1, cy + 2, cx + 3, cy - 2, color);
}

void icon_alert_circle(LovyanGFX &g, int cx, int cy, uint32_t color)
{
  g.drawCircle(cx, cy, 6, color);
  g.drawFastVLine(cx, cy - 3, 4, color);
  g.drawPixel(cx, cy + 3, color);
}

void icon_backspace(LovyanGFX &g, int cx, int cy, uint32_t color)
{
  int l = cx - 11, r = cx + 11, t = cy - 8, b = cy + 8;
  g.drawLine(l, cy, l + 7, t, color);
  g.drawLine(l, cy, l + 7, b, color);
  g.drawFastHLine(l + 7, t, r - l - 7, color);
  g.drawFastHLine(l + 7, b, r - l - 7, color);
  g.drawFastVLine(r, t, b - t + 1, color);
  g.drawLine(cx - 1, cy - 4, cx + 7, cy + 4, color);
  g.drawLine(cx + 7, cy - 4, cx - 1, cy + 4, color);
}

// Rounded rectangle with a dashed edge, 2 px wide
void dashed_round_rect(LovyanGFX &g, int x, int y, int w, int h, int r, uint32_t color)
{
  g.fillArc(x + r, y + r, r - 1, r, 180, 270, color);
  g.fillArc(x + w - 1 - r, y + r, r - 1, r, 270, 360, color);
  g.fillArc(x + w - 1 - r, y + h - 1 - r, r - 1, r, 0, 90, color);
  g.fillArc(x + r, y + h - 1 - r, r - 1, r, 90, 180, color);
  for (int i = x + r + 3; i < x + w - r - 3; i += 10)
  {
    int len = min(6, x + w - r - 3 - i);
    g.fillRect(i, y, len, 2, color);
    g.fillRect(i, y + h - 2, len, 2, color);
  }
  for (int i = y + r + 3; i < y + h - r - 3; i += 10)
  {
    int len = min(6, y + h - r - 3 - i);
    g.fillRect(x, i, 2, len, color);
    g.fillRect(x + w - 2, i, 2, len, color);
  }
}

// ------------------------------------------------------------------ header and nav

// leading: 0 = nothing, 1 = back chevron, 2 = close cross
void ui_header(const String &title, const String &sub, int leading, bool full_status)
{
  header_full = full_status;
  tft.fillRect(0, 0, SCREEN_W, HEADER_H - 1, C_BAR);
  tft.drawFastHLine(0, HEADER_H - 1, SCREEN_W, C_LINE);

  int x = 12;
  if (leading == 1)
  {
    icon_chevron_left(tft, 12, 20, C_ACCENT);
    x = 32;
  }
  else if (leading == 2)
  {
    icon_close(tft, 19, 20, C_ACCENT);
    x = 36;
  }

  tft.setFont(F_TITLE);
  String t = fit(tft, title, (full_status ? 310 : 260) - x);
  text(tft, F_TITLE, C_TEXT, t, x, 27, TX_L);
  if (sub.length())
  {
    int tw = tft.textWidth(t.c_str());
    text(tft, F_SMALL, C_MUTED, sub, x + tw + 8, 26, TX_L);
  }
  ui_header_status();
}

// Clock, and on top-level pages the Wi-Fi and LoRa indicators
void ui_header_status()
{
  if (page == PG_CONFIRM) return;

  if (header_full)
    tft.fillRect(320, 0, SCREEN_W - 320, HEADER_H - 1, C_BAR);
  else
    tft.fillRect(404, 0, SCREEN_W - 404, HEADER_H - 1, C_BAR);

  text(tft, F_VALUE, time_valid ? C_TEXT : C_FAINT, global_time, 468, 28, TX_R);
  if (!header_full) return;

  uint32_t lora_color = C_FAINT;
  if (!lora.isOk()) lora_color = C_RED;
  else if (lora_heard && now_s() - lora_last_packet_s < LORA_ACTIVE_S) lora_color = C_GOOD;
  text(tft, F_SMALL, C_MUTED, "LoRa", 398, 25, TX_R);
  tft.setFont(F_SMALL);
  tft.fillCircle(398 - tft.textWidth("LoRa") - 8, 21, 3, lora_color);

  bool up = WiFi.status() == WL_CONNECTED;
  icon_wifi(tft, 342, 27, up ? C_GOOD : C_FAINT, !up);
}

void ui_nav(int active)
{
  static const char *labels[3] = {"Sensors", "Relays", "Settings"};
  tft.fillRect(0, NAV_Y, SCREEN_W, SCREEN_H - NAV_Y, C_BAR);
  tft.drawFastHLine(0, NAV_Y, SCREEN_W, C_LINE);
  tft.setFont(F_BODY);
  for (int i = 0; i < 3; i++)
  {
    uint32_t color = i == active ? C_ACCENT : C_FAINT;
    int w = tft.textWidth(labels[i]);
    int left = 80 + i * 160 - (18 + 7 + w) / 2;
    int cy = 299;
    if (i == 0) icon_droplet(tft, left + 9, cy, color);
    if (i == 1) icon_toggle(tft, left + 9, cy, color);
    if (i == 2) icon_gear(tft, left + 9, cy, color, C_BAR);
    text(tft, F_BODY, color, labels[i], left + 25, 306, TX_L);
  }
}

// Plain screen with one line of text, used while starting up
void boot_message(const char *msg)
{
  tft.fillScreen(C_BG);
  text(tft, F_TITLE, C_TEXT, "Soil gateway", SCREEN_W / 2, 150, TX_C);
  text(tft, F_BODY, C_MUTED, msg, SCREEN_W / 2, 180, TX_C);
}

// ------------------------------------------------------------------ touch

// Tap check ("taps" on serial): a red cross where the tap registered, and the raw data
void mark_tap(int x, int y)
{
  tft.drawFastHLine(x - 10, y, 21, 0xFF0000u);
  tft.drawFastVLine(x, y - 10, 21, 0xFF0000u);
  tft.drawCircle(x, y, 5, 0xFF0000u);
  Serial.printf("Tap at %d,%d (panel %d,%d, fingers %d, event %d) on page %d\n",
                x, y, touch_raw[0], touch_raw[1], ft6236_last_points, ft6236_last_event, (int)page);
}

// Returns true once per touch, when the finger goes down
bool read_tap(int &x, int &y)
{
  static bool down = false;
  static unsigned long last_release = 0;
  static unsigned long last_poll = 0;

  if (millis() - last_poll < 15) return false;
  last_poll = millis();

  int pos[2] = {-1, -1};
  bool touching = get_touch(pos) && pos[0] >= 0;
  if (touching)
  {
    if (down) return false;
    down = true;
    //Ignore the panel briefly losing and finding the finger
    if (millis() - last_release < 80) return false;
    x = pos[0];
    y = pos[1];
    return true;
  }
  if (down)
  {
    down = false;
    last_release = millis();
  }
  return false;
}

// ------------------------------------------------------------------ touch calibration
// "calib" on serial: tap the centre of nine crosses in turn. The gateway fits how the
// panel's readings map to the screen, checks the fit, then uses it and keeps it in flash.

const int CAL_N = 9;
const int16_t cal_pts[CAL_N][2] = {
  {30, 30},  {240, 30},  {450, 30},
  {30, 160}, {240, 160}, {450, 160},
  {30, 290}, {240, 290}, {450, 290}};
float cal_px[CAL_N], cal_py[CAL_N];   // Mean panel reading for each cross

void calib_draw_step()
{
  tft.fillScreen(C_BG);
  text(tft, F_TITLE, C_TEXT, "Touch calibration", SCREEN_W / 2, 105, TX_C);
  text(tft, F_BODY, C_MUTED, "Tap the centre of the cross  (" + String(calib_step + 1) + " of " + String(CAL_N) + ")",
       SCREEN_W / 2, 225, TX_C);
  int x = cal_pts[calib_step][0], y = cal_pts[calib_step][1];
  tft.drawFastHLine(x - 14, y, 29, C_ACCENT);
  tft.drawFastVLine(x, y - 14, 29, C_ACCENT);
  tft.drawCircle(x, y, 7, C_ACCENT);
}

void calib_start()
{
  calib_step = 0;
  calib_draw_step();
  Serial.println("Touch calibration: tap the centre of each cross on the screen");
}

void calib_finish()
{
  float sx[CAL_N], sy[CAL_N];
  for (int i = 0; i < CAL_N; i++)
  {
    sx[i] = cal_pts[i][0];
    sy[i] = cal_pts[i][1];
  }
  TouchCal c;
  float rms = 0, worst = 0;
  bool fitted = touch_cal_fit(sx, sy, cal_px, cal_py, CAL_N, c, rms, worst);
  //A sound fit keeps the scale near 1 and lands every cross within a few pixels
  float scale = c.x[1] * c.y[2] - c.x[2] * c.y[1];
  bool good = fitted && fabsf(scale) > 0.6f && fabsf(scale) < 1.6f && rms < 10 && worst < 20;

  if (fitted)
  {
    Serial.printf("Touch fit: x = %.2f %+.4f*px %+.4f*py, y = %.2f %+.4f*px %+.4f*py\n",
                  c.x[0], c.x[1], c.x[2], c.y[0], c.y[1], c.y[2]);
    for (int i = 0; i < CAL_N; i++)
    {
      float x, y;
      touch_cal_map(c, cal_px[i], cal_py[i], x, y);
      Serial.printf("  cross %d at %d,%d: panel %.1f,%.1f, fitted %.1f,%.1f\n",
                    i + 1, cal_pts[i][0], cal_pts[i][1], cal_px[i], cal_py[i], x, y);
    }
    Serial.printf("Error left: %.1f px rms, %.1f px worst\n", rms, worst);
  }
  if (good) touch_cal_set(c);
  Serial.println(good ? "Touch calibration saved" : "Touch calibration NOT saved: the taps didn't fit well");

  calib_step = CAL_N;   //Waiting for the tap that closes the result
  tft.fillScreen(C_BG);
  text(tft, F_TITLE, good ? C_ACCENT : C_RED_TEXT, good ? "Calibration saved" : "Calibration not saved",
       SCREEN_W / 2, 140, TX_C);
  text(tft, F_BODY, C_MUTED, good ? "Taps now line up with the screen" : "Taps were too scattered. Try again.",
       SCREEN_W / 2, 175, TX_C);
  text(tft, F_BODY, C_FAINT, "Tap anywhere to continue", SCREEN_W / 2, 215, TX_C);
}

// Runs in place of the normal tap handling while calibrating. Each touch is averaged
// from finger-down to release, so a slight wobble doesn't move the cross.
void calib_poll()
{
  static unsigned long last_poll = 0;
  static unsigned long up_since = 0;
  static int n = 0;
  static float first_x, first_y, sum_x, sum_y;

  if (millis() - last_poll < 15) return;
  last_poll = millis();

  int pos[2] = {-1, -1};
  if (get_touch(pos) && pos[0] >= 0)
  {
    if (n == 0)
    {
      first_x = touch_raw[0];
      first_y = touch_raw[1];
      sum_x = sum_y = 0;
    }
    n++;
    sum_x += touch_raw[0];
    sum_y += touch_raw[1];
    up_since = 0;
    return;
  }
  if (n == 0) return;
  //The panel briefly losing the finger doesn't end the touch
  if (up_since == 0) up_since = millis();
  if (millis() - up_since < 80) return;

  float mean_x = sum_x / n, mean_y = sum_y / n;
  int samples = n;
  n = 0;

  if (calib_step >= CAL_N)
  {
    calib_step = -1;
    saver_last_touch = millis();
    redraw_page();
    return;
  }

  //Ignore a tap nowhere near the cross, such as a stray touch
  int plain[2] = {(int)lroundf(mean_x), (int)lroundf(mean_y)};
  pos_rotation(plain, SCREEN_ROTATION);
  int tx = cal_pts[calib_step][0], ty = cal_pts[calib_step][1];
  if (abs(plain[0] - tx) > 60 || abs(plain[1] - ty) > 60)
  {
    Serial.printf("  cross %d: tap at %d,%d is too far from the cross, ignored\n", calib_step + 1, plain[0], plain[1]);
    return;
  }
  cal_px[calib_step] = mean_x;
  cal_py[calib_step] = mean_y;
  Serial.printf("  cross %d at %d,%d: panel %.1f,%.1f (first %.0f,%.0f, %d samples)\n",
                calib_step + 1, tx, ty, mean_x, mean_y, first_x, first_y, samples);

  if (++calib_step < CAL_N) calib_draw_step();
  else calib_finish();
}
