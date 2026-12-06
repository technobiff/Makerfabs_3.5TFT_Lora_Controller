// The screens. Each page has a draw function, a tap handler and live updates
// in page_update(); nothing here blocks, so LoRa and HTTP keep running.

void page_show(PageId p)
{
  //Stop polling the relay box when leaving its page
  if (page == PG_RELAYS && p != PG_RELAYS) relay_next_query = 0;

  page = p;
  sensor_dirty = 0;
  relay_dirty = false;
  redraw_page();

  //Ask the relay box for its state as soon as its page opens
  if (p == PG_RELAYS && relay_count > 0) relay_query(relay_sel);
}

// Draws the whole current page; no side effects, so screenshots can call it
void redraw_page()
{
  if (saver_on)
  {
    draw_saver();
    return;
  }
  switch (page)
  {
    case PG_SENSORS: draw_sensors_page(); break;
    case PG_DETAIL:  draw_detail_page(); break;
    case PG_RELAYS:  draw_relays_page(); break;
    case PG_SETTINGS: draw_settings_page(); break;
    case PG_KEYPAD:  draw_keypad_page(); break;
    case PG_CONFIRM: draw_confirm_page(); break;
  }
}

void page_tap(int x, int y)
{
  //Bottom navigation on the top-level pages
  if ((page == PG_SENSORS || page == PG_RELAYS || page == PG_SETTINGS) && y >= NAV_Y)
  {
    PageId target = x < 160 ? PG_SENSORS : x < 320 ? PG_RELAYS : PG_SETTINGS;
    if (target != page) page_show(target);
    return;
  }

  switch (page)
  {
    case PG_SENSORS: sensors_tap(x, y); break;
    case PG_DETAIL:  detail_tap(x, y); break;
    case PG_RELAYS:  relays_tap(x, y); break;
    case PG_SETTINGS: settings_tap(x, y); break;
    case PG_KEYPAD:  keypad_tap(x, y); break;
    case PG_CONFIRM: confirm_tap(x, y); break;
  }
}

void page_update()
{
  static unsigned long last_tick = 0;
  static uint32_t ticks = 0;
  bool tick = millis() - last_tick >= 1000;
  if (tick)
  {
    last_tick = millis();
    ticks++;
  }

  if (header_dirty)
  {
    header_dirty = false;
    ui_header_status();
  }

  switch (page)
  {
    case PG_SENSORS:
      for (int i = 0; i < soilNodes.count(); i++)
        if (sensor_dirty & (1 << i)) draw_card(i);
      if ((sensor_dirty & DIRTY_UNKNOWN) && soilNodes.count() == 0) draw_sensor_hints();
      //Cards go grey when a sensor stops reporting
      if (tick && ticks % 60 == 0)
        for (int i = 0; i < soilNodes.count(); i++) draw_card(i);
      //The LoRa dot fades after half an hour of silence
      if (tick && ticks % 60 == 30) ui_header_status();
      break;

    case PG_DETAIL:
      if (sensor_dirty & (1 << detail_index)) draw_detail_body();
      else if (tick && ticks % 15 == 0) draw_detail_stats();
      break;

    case PG_RELAYS:
      if (relay_dirty) draw_relays_body();
      else if (tick) draw_relay_status();
      //Keep asking while the page is open: every 10 s until it answers, then every minute
      if (relay_count > 0 && relay_waiting < 0 && relay_next_query == 0)
        relay_schedule_query(relay_sel, relays[relay_sel].hasReply ? 60000 : 10000);
      break;

    case PG_SETTINGS:
      if (tick && ticks % 5 == 0) draw_settings_body();
      break;

    case PG_KEYPAD:
      if (sensor_dirty & DIRTY_UNKNOWN) draw_keypad_entry();
      break;

    case PG_CONFIRM:
      break;
  }

  sensor_dirty = 0;
  relay_dirty = false;
}

// ================================================================== sensor grid

Rect card_rect(int i)
{
  Rect r = {(int16_t)(GRID_X + (i % 4) * (CARD_W + GRID_GAP)), (int16_t)(GRID_Y + (i / 4) * (CARD_H + GRID_GAP)), CARD_W, CARD_H};
  return r;
}

void draw_sensors_page()
{
  tft.fillScreen(C_BG);
  ui_header(config.title, "", 0, true);
  for (int i = 0; i < soilNodes.count(); i++) draw_card(i);
  if (soilNodes.count() < MAX_SENSORS)
  {
    Rect r = card_rect(soilNodes.count());
    render_add_card(tft, r.x, r.y);
  }
  if (soilNodes.count() == 0) draw_sensor_hints();
  ui_nav(0);
}

void draw_card(int i)
{
  Rect r = card_rect(i);
  if (sprite_ok)
  {
    render_card(sprite, 0, 0, i);
    sprite.pushSprite(&tft, r.x, r.y);
  }
  else
  {
    render_card(tft, r.x, r.y, i);
  }
}

void render_card(LovyanGFX &g, int x, int y, int i)
{
  SoilNode &n = soilNodes.node[i];
  uint32_t now = now_s();
  bool stale = n.isStale(now);
  int status = n.getStatus();
  StatusStyle s = status_style(status);
  const int inner = CARD_W - 16;

  g.fillRect(x, y, CARD_W, CARD_H, C_BG);
  g.fillRoundRect(x, y, CARD_W, CARD_H, 10, stale ? C_CARD_DIM : C_CARD);

  //Name, then the ID with the battery (or an offline mark) on the right
  g.setFont(F_BODY);
  text(g, F_BODY, stale ? C_MUTED : C_TEXT, fit(g, n.displayName(), inner), x + 8, y + 21, TX_L);
  text(g, F_SMALL, C_MUTED, n.getId_str(), x + 8, y + 37, TX_L);
  if (stale)
    icon_wifi(g, x + CARD_W - 16, y + 38, C_FAINT, true);
  else
    icon_battery(g, x + CARD_W - 27, y + 29, n.batteryBars(), n.batteryLow() ? C_RED : C_MUTED);

  if (stale)
  {
    text(g, F_BIG, C_GHOST, "--", x + 8, y + 68, TX_L);
    g.fillRoundRect(x + 8, y + 76, inner, 6, 3, C_TRACK);
    String msg = n.hasData() ? "Offline " + duration_short(now - n.lastSeen()) : String("No data yet");
    text(g, F_SMALL, C_MUTED, msg, x + 8, y + 98, TX_L);
    return;
  }

  int pct = (int)(n.moisturePercent() + 0.5f);
  text(g, F_BIG, C_TEXT, String(pct) + "%", x + 8, y + 68, TX_L);

  g.fillRoundRect(x + 8, y + 76, inner, 6, 3, C_TRACK);
  int fill = pct * inner / 100;
  if (pct > 0 && fill < 6) fill = 6;
  if (fill > 0) g.fillRoundRect(x + 8, y + 76, fill, 6, 3, s.bar);

  int pw = pill(g, x + 8, y + 87, 15, s.label, s.pillBg, s.pillText);

  //Air temperature; drop the decimal if it doesn't fit next to the pill
  String t = String(n.temp(), 1);
  g.setFont(F_SMALL);
  if (pw + g.textWidth(t.c_str()) + 12 > inner) t = String((int)lroundf(n.temp()));
  text_degrees(g, F_SMALL, C_MUTED, t, "", x + CARD_W - 8, y + 99, 2, 9);

  if (status == ML_VDRY)
  {
    g.drawRoundRect(x, y, CARD_W, CARD_H, 10, C_RED);
    g.drawRoundRect(x + 1, y + 1, CARD_W - 2, CARD_H - 2, 9, C_RED);
  }
}

void render_add_card(LovyanGFX &g, int x, int y)
{
  g.fillRect(x, y, CARD_W, CARD_H, C_BG);
  dashed_round_rect(g, x, y, CARD_W, CARD_H, 10, C_TRACK);
  icon_plus(g, x + CARD_W / 2, y + 44, 11, C_FAINT);
  text(g, F_BODY, C_FAINT, "Add sensor", x + CARD_W / 2, y + 78, TX_C);
}

// Shown next to the Add card when there are no sensors yet
void draw_sensor_hints()
{
  const int x = 134;
  tft.fillRect(x, GRID_Y, SCREEN_W - x, 200, C_BG);
  text(tft, F_TITLE, C_TEXT, "No sensors yet", x, 72, TX_L);
  text(tft, F_SMALL, C_MUTED, "Tap Add sensor and type the ID from the", x, 96, TX_L);
  text(tft, F_SMALL, C_MUTED, "sensor's label, or list your sensors in", x, 112, TX_L);
  text(tft, F_SMALL, C_MUTED, "config.txt on the SD card.", x, 128, TX_L);

  int y = 156;
  if (config_error.length())
  {
    tft.setFont(F_SMALL);
    icon_alert_circle(tft, x + 6, y - 4, C_WARN);
    text(tft, F_SMALL, C_WARN, fit(tft, "config.txt: " + config_error, SCREEN_W - x - 30), x + 18, y, TX_L);
    y += 24;
  }

  String heard;
  for (int i = 0; i < unknown_count; i++)
  {
    if (unknown_ids[i] / 10000 != 1) continue;
    char id[12];
    snprintf(id, sizeof(id), "ID%06d", unknown_ids[i]);
    if (heard.length()) heard += ", ";
    heard += id;
  }
  if (heard.length())
  {
    tft.setFont(F_SMALL);
    text(tft, F_SMALL, C_ACCENT, fit(tft, "Heard nearby: " + heard, SCREEN_W - x - 12), x, y, TX_L);
  }
}

void sensors_tap(int x, int y)
{
  for (int i = 0; i < soilNodes.count(); i++)
  {
    if (card_rect(i).hit(x, y))
    {
      page_detail(i);
      return;
    }
  }
  if (soilNodes.count() < MAX_SENSORS && card_rect(soilNodes.count()).hit(x, y))
  {
    kp_return = PG_SENSORS;
    page_keypad(KP_SOIL);
  }
}

// ================================================================== sensor detail

const Rect detail_remove = {326, 8, 72, 24};

void page_detail(int i)
{
  if (i < 0 || i >= soilNodes.count()) return;
  detail_index = i;
  page_show(PG_DETAIL);
}

void draw_detail_page()
{
  SoilNode &n = soilNodes.node[detail_index];
  tft.fillScreen(C_BG);
  ui_header(n.displayName(), n.name()[0] ? n.getId_str() : String(""), 1, false);

  tft.drawRoundRect(detail_remove.x, detail_remove.y, detail_remove.w, detail_remove.h, 8, C_TRACK);
  text(tft, F_SMALL, C_MUTED, "Remove", detail_remove.x + detail_remove.w / 2, detail_remove.y + 17, TX_C);

  draw_detail_body();
}

void draw_detail_body()
{
  SoilNode &n = soilNodes.node[detail_index];
  tft.fillRect(0, HEADER_H, SCREEN_W, SCREEN_H - HEADER_H, C_BG);

  //Moisture ring
  const int cx = 89, cy = 125, r0 = 54, r1 = 66;
  tft.fillArc(cx, cy, r0, r1, 0, 360, C_TRACK);
  bool has = n.hasData();
  int status = n.getStatus();
  StatusStyle s = status_style(status);
  if (has)
  {
    float pct = n.moisturePercent();
    if (pct > 0.5f)
    {
      float end = 270 + pct * 3.6f;
      if (end <= 360)
      {
        tft.fillArc(cx, cy, r0, r1, 270, end, s.bar);
      }
      else
      {
        tft.fillArc(cx, cy, r0, r1, 270, 360, s.bar);
        tft.fillArc(cx, cy, r0, r1, 0, end - 360, s.bar);
      }
      //Round ends
      const float mid = (r0 + r1) / 2.0f;
      const float half = (r1 - r0) / 2.0f;
      tft.fillCircle(cx, cy - (int)mid, (int)half, s.bar);
      float a = end * DEG_TO_RAD;
      tft.fillCircle(cx + (int)lroundf(mid * cosf(a)), cy + (int)lroundf(mid * sinf(a)), (int)half, s.bar);
    }
    int p = (int)(pct + 0.5f);
    text(tft, p >= 100 ? F_BIG : F_HUGE, C_TEXT, String(p) + "%", cx, cy + 6, TX_C);
  }
  else
  {
    text(tft, F_HUGE, C_GHOST, "--", cx, cy + 6, TX_C);
  }
  tft.setFont(F_SMALL);
  int pw = tft.textWidth(s.label) + 14;
  pill(tft, cx - pw / 2, cy + 14, 16, s.label, s.pillBg, s.pillText);

  draw_detail_stats();
  draw_detail_trend();
}

// One of the six small cards next to the ring
void stat_card(int col, int row, const char *label, const String &value, uint32_t color, bool degrees)
{
  const int x = 180 + col * 147;
  const int y = 48 + row * 52;
  tft.fillRoundRect(x, y, 139, 46, 8, C_CARD);
  text(tft, F_SMALL, C_MUTED, label, x + 10, y + 16, TX_L);
  if (degrees)
    text_degrees(tft, F_VALUE, color, value, "C", x + 10, y + 38, 0, 17);
  else
    text(tft, F_VALUE, color, value, x + 10, y + 38, TX_L);
}

void draw_detail_stats()
{
  SoilNode &n = soilNodes.node[detail_index];
  if (!n.hasData())
  {
    stat_card(0, 0, "Air temp", "--", C_FAINT, false);
    stat_card(1, 0, "Air humidity", "--", C_FAINT, false);
    stat_card(0, 1, "Battery", "--", C_FAINT, false);
    stat_card(1, 1, "Signal", "--", C_FAINT, false);
    stat_card(0, 2, "Updated", "Never", C_FAINT, false);
    stat_card(1, 2, "Soil ADC", "--", C_FAINT, false);
    return;
  }
  uint32_t now = now_s();
  stat_card(0, 0, "Air temp", String(n.temp(), 1), C_TEXT, true);
  stat_card(1, 0, "Air humidity", String(n.humidity(), 0) + "%", C_TEXT, false);
  stat_card(0, 1, "Battery", String(n.batteryVolts(), 2) + " V", n.batteryLow() ? C_RED_TEXT : C_TEXT, false);
  stat_card(1, 1, "Signal", String(n.rssi()) + " dBm", C_TEXT, false);
  stat_card(0, 2, "Updated", ago(now - n.lastSeen()), n.isStale(now) ? C_WARN : C_TEXT, false);
  stat_card(1, 2, "Soil ADC", String(n.moisture()), C_TEXT, false);
}

// Moisture over the last 24 hours, one point per half hour
void draw_detail_trend()
{
  SoilNode &n = soilNodes.node[detail_index];
  const int x = 14, y = 206, w = 452, h = 106;
  const int gx = x + 10, gw = w - 20, gy = y + 24, gh = 56;

  tft.fillRoundRect(x, y, w, h, 10, C_CARD);
  text(tft, F_SMALL, C_MUTED, "Moisture, last 24 h", x + 10, y + 16, TX_L);

  uint32_t cur = now_s() / HIST_SLOT_S;
  int lo = 101, hi = -1, points = 0;
  for (int k = 0; k < HIST_LEN; k++)
  {
    if (cur + k < (uint32_t)(HIST_LEN - 1)) continue;
    uint8_t v = n.historyAt(cur - (HIST_LEN - 1) + k);
    if (v == HIST_EMPTY) continue;
    points++;
    if (v < lo) lo = v;
    if (v > hi) hi = v;
  }
  if (points)
    text(tft, F_SMALL, C_MUTED, "min " + String(lo) + "%   max " + String(hi) + "%", x + w - 10, y + 16, TX_R);

  //Shade the OK band (ADC_DRY..ADC_OK) using this sensor's calibration
  int dry = n.calDry() ? n.calDry() : SoilNode::defaultDry;
  int wet = n.calWet() ? n.calWet() : SoilNode::defaultWet;
  if (dry != wet)
  {
    float p_lo = (float)(dry - ADC_DRY) * 100.0f / (dry - wet);
    float p_hi = (float)(dry - ADC_OK) * 100.0f / (dry - wet);
    p_lo = constrain(p_lo, 0.0f, 100.0f);
    p_hi = constrain(p_hi, 0.0f, 100.0f);
    int y_top = gy + gh - (int)(p_hi * gh / 100);
    int y_bot = gy + gh - (int)(p_lo * gh / 100);
    if (y_bot > y_top) tft.fillRect(gx, y_top, gw, y_bot - y_top, C_OK_BAND);
  }

  text(tft, F_SMALL, C_FAINT, "24 h ago", gx, y + h - 8, TX_L);
  text(tft, F_SMALL, C_FAINT, "12 h", gx + gw / 2, y + h - 8, TX_C);
  text(tft, F_SMALL, C_FAINT, "now", gx + gw, y + h - 8, TX_R);

  if (!points)
  {
    text(tft, F_SMALL, C_MUTED, "No readings since the gateway started", gx + gw / 2, gy + gh / 2 + 4, TX_C);
    return;
  }

  int px = -1, py = -1;
  for (int k = 0; k < HIST_LEN; k++)
  {
    uint8_t v = HIST_EMPTY;
    if (cur + k >= (uint32_t)(HIST_LEN - 1)) v = n.historyAt(cur - (HIST_LEN - 1) + k);
    if (v == HIST_EMPTY)
    {
      px = -1;
      continue;
    }
    int xx = gx + k * (gw - 1) / (HIST_LEN - 1);
    int yy = gy + gh - 1 - v * (gh - 2) / 100;
    if (px >= 0)
      thick_line(tft, px, py, xx, yy, C_ACCENT);
    else
      tft.fillCircle(xx, yy, 2, C_ACCENT);
    px = xx;
    py = yy;
  }
}

void detail_tap(int x, int y)
{
  if (detail_remove.hit(x, y))
  {
    page_confirm(CF_REMOVE_SENSOR, detail_index, PG_DETAIL);
    return;
  }
  if (y < HEADER_H && x < 300) page_show(PG_SENSORS);
}

// ================================================================== relays

Rect relay_chip[MAX_RELAYS + 1];
int relay_chip_count = 0;   // Chips drawn, including "+ Add"
const Rect relay_add_empty = {150, 196, 180, 42};
const Rect relay_remove_btn = {206, 232, 92, 40};
const Rect relay_send_btn = {306, 232, 164, 40};

Rect relay_toggle_rect(int c)
{
  Rect r = {(int16_t)(10 + (c % 2) * 234), (int16_t)(80 + (c / 2) * 74), 226, 66};
  return r;
}

void draw_relays_page()
{
  tft.fillScreen(C_BG);
  ui_header("Relays", "", 0, true);
  if (relay_sel >= relay_count) relay_sel = 0;
  draw_relays_body();
  ui_nav(1);
}

void draw_relays_body()
{
  tft.fillRect(0, HEADER_H, SCREEN_W, NAV_Y - HEADER_H, C_BG);
  relay_chip_count = 0;

  if (relay_count == 0)
  {
    icon_toggle(tft, SCREEN_W / 2, 100, C_FAINT);
    text(tft, F_TITLE, C_TEXT, "No relay boxes yet", SCREEN_W / 2, 142, TX_C);
    text(tft, F_SMALL, C_MUTED, "Relay box IDs start with 03, MOSFET drivers with 06.", SCREEN_W / 2, 168, TX_C);
    button(tft, relay_add_empty, "Add relay box", C_BUTTON, C_BUTTON_INK);
    return;
  }

  if (relay_sel >= relay_count) relay_sel = 0;

  //Device chips
  int x = 10;
  tft.setFont(F_SMALL);
  for (int i = 0; i < relay_count; i++)
  {
    RelayDevice &r = relays[i];
    char id[12];
    snprintf(id, sizeof(id), "ID%06d", r.id);
    String label = r.name[0] ? String(r.name) : String(id);
    bool online = r.hasReply && now_s() - r.lastReplyS < 600;
    String state = online ? "online" : (relay_waiting == i ? "asking..." : (r.hasReply ? "seen " + ago(now_s() - r.lastReplyS) : "no reply"));
    int w = tft.textWidth(label.c_str()) + tft.textWidth(state.c_str()) + 34;
    uint32_t bg = online ? C_ONLINE_BG : C_CARD;
    uint32_t fg = online ? C_ONLINE_TX : C_MUTED;
    tft.fillRoundRect(x, 46, w, 26, 13, bg);
    if (i == relay_sel && relay_count > 1) tft.drawRoundRect(x, 46, w, 26, 13, C_ACCENT);
    text(tft, F_SMALL, fg, label, x + 12, 63, TX_L);
    int dx = x + 12 + tft.textWidth(label.c_str()) + 5;
    tft.fillCircle(dx, 59, 2, fg);
    text(tft, F_SMALL, fg, state, dx + 6, 63, TX_L);
    relay_chip[relay_chip_count++] = {(int16_t)x, 44, (int16_t)w, 30};
    x += w + 8;
  }
  if (relay_count < MAX_RELAYS)
  {
    const int w = 64;
    tft.drawRoundRect(x, 46, w, 26, 13, C_TRACK);
    icon_plus(tft, x + 16, 59, 4, C_FAINT);
    text(tft, F_SMALL, C_FAINT, "Add", x + 26, 63, TX_L);
    relay_chip[relay_chip_count++] = {(int16_t)x, 44, (int16_t)w, 30};
  }

  for (int c = 0; c < RELAY_CHANNELS; c++) draw_relay_toggle(c);
  draw_relay_status();
  draw_relay_buttons();
}

void draw_relay_toggle(int c)
{
  RelayDevice &r = relays[relay_sel];
  Rect b = relay_toggle_rect(c);
  bool known = r.hasReply;
  bool on = known && r.wanted[c];
  bool changed = known && r.wanted[c] != r.state[c];

  tft.fillRoundRect(b.x, b.y, b.w, b.h, 10, on ? C_ON : C_CARD);
  tft.setFont(F_BODY);
  text(tft, F_BODY, C_TEXT, fit(tft, r.channel[c], b.w - 80), b.x + 14, b.y + 30, TX_L);
  String sub = (relay_is_mos(r.id) ? "Output " : "Relay ") + String(c + 1);
  if (changed) sub += on ? "  -  will turn on" : "  -  will turn off";
  text(tft, F_SMALL, changed ? C_ACCENT : (on ? C_ON_SUB : C_MUTED), sub, b.x + 14, b.y + 50, TX_L);

  if (!known)
    text(tft, F_VALUE, C_GHOST, "--", b.x + b.w - 14, b.y + 42, TX_R);
  else if (on)
    text(tft, F_TITLE, C_TEXT, "On", b.x + b.w - 14, b.y + 42, TX_R);
  else
    text(tft, F_VALUE, C_MUTED, "Off", b.x + b.w - 14, b.y + 42, TX_R);
}

void draw_relay_status()
{
  if (page != PG_RELAYS || relay_count == 0) return;
  RelayDevice &r = relays[relay_sel];
  String msg;
  uint32_t color = C_MUTED;
  if (relay_waiting == relay_sel) msg = "Asking the relay box...";
  else if (relay_no_reply) { msg = "No reply. Tap its name to retry."; color = C_WARN; }
  else if (r.hasReply) msg = "Last reply " + ago(now_s() - r.lastReplyS);
  else msg = "Not heard from yet";

  tft.fillRect(10, 236, 192, 32, C_BG);
  tft.setFont(F_SMALL);
  text(tft, F_SMALL, color, fit(tft, msg, 190), 10, 256, TX_L);
}

void draw_relay_buttons()
{
  RelayDevice &r = relays[relay_sel];
  tft.fillRoundRect(relay_remove_btn.x, relay_remove_btn.y, relay_remove_btn.w, relay_remove_btn.h, 8, C_BG);
  tft.drawRoundRect(relay_remove_btn.x, relay_remove_btn.y, relay_remove_btn.w, relay_remove_btn.h, 8, C_TRACK);
  text(tft, F_SMALL, C_MUTED, "Remove", relay_remove_btn.x + relay_remove_btn.w / 2, relay_remove_btn.y + 25, TX_C);

  bool enabled = relay_has_changes(r);
  button(tft, relay_send_btn, "Send changes", enabled ? C_BUTTON : C_TRACK, enabled ? C_BUTTON_INK : C_FAINT);
}

void relays_tap(int x, int y)
{
  if (relay_count == 0)
  {
    if (relay_add_empty.hit(x, y))
    {
      kp_return = PG_RELAYS;
      page_keypad(KP_RELAY);
    }
    return;
  }

  for (int i = 0; i < relay_chip_count; i++)
  {
    if (!relay_chip[i].hit(x, y)) continue;
    if (i >= relay_count)
    {
      kp_return = PG_RELAYS;
      page_keypad(KP_RELAY);
      return;
    }
    relay_sel = i;
    relay_next_query = 0;
    relay_query(i);
    draw_relays_body();
    return;
  }

  RelayDevice &r = relays[relay_sel];
  for (int c = 0; c < RELAY_CHANNELS; c++)
  {
    if (!relay_toggle_rect(c).hit(x, y)) continue;
    if (!r.hasReply)
    {
      relay_no_reply = false;
      relay_query(relay_sel);
      draw_relay_status();
      return;
    }
    r.wanted[c] = r.wanted[c] ? 0 : 1;
    draw_relay_toggle(c);
    draw_relay_buttons();
    return;
  }

  if (relay_send_btn.hit(x, y) && relay_has_changes(r))
  {
    relay_send(relay_sel);
    tft.fillRect(10, 236, 192, 32, C_BG);
    text(tft, F_SMALL, C_ACCENT, "Sent. Checking...", 10, 256, TX_L);
    return;
  }

  if (relay_remove_btn.hit(x, y)) page_confirm(CF_REMOVE_RELAY, relay_sel, PG_RELAYS);
}

// ================================================================== settings

const Rect settings_add_relay = {10, 230, 226, 40};
const Rect settings_remove_all = {244, 230, 226, 40};

void draw_settings_page()
{
  tft.fillScreen(C_BG);
  ui_header("Settings", "", 0, true);
  tft.fillRoundRect(10, 48, 226, 174, 10, C_CARD);
  tft.fillRoundRect(244, 48, 226, 174, 10, C_CARD);
  draw_settings_body();
  button(tft, settings_add_relay, "Add relay box", C_CARD, C_TEXT);
  button(tft, settings_remove_all, "Remove all devices", C_DANGER_BG, C_RED_TEXT);
  ui_nav(2);
}

void settings_row(int col, int row, const char *label, const String &value, uint32_t color)
{
  const int x = col ? 244 : 10;
  const int y = 52 + row * 42;
  tft.fillRect(x + 8, y, 210, 40, C_CARD);
  text(tft, F_SMALL, C_MUTED, label, x + 12, y + 14, TX_L);
  tft.setFont(F_BODY);
  text(tft, F_BODY, color, fit(tft, value, 202), x + 12, y + 33, TX_L);
}

void draw_settings_body()
{
  bool configured = config.ssid[0] != '\0';
  bool up = WiFi.status() == WL_CONNECTED;
  String ip = up ? WiFi.localIP().toString() : String("");

  if (!configured)
    settings_row(0, 0, "Wi-Fi", "Not set up in config.txt", C_WARN);
  else
    settings_row(0, 0, "Wi-Fi", String(config.ssid) + (up ? "" : "  (connecting)"), up ? C_TEXT : C_WARN);
  settings_row(0, 1, "IP address", up ? ip + (config.staticIp ? "  (fixed)" : "") : String("--"), up ? C_TEXT : C_FAINT);
  settings_row(0, 2, "Wi-Fi signal", up ? String(WiFi.RSSI()) + " dBm" : String("--"), up ? C_TEXT : C_FAINT);
  if (config_error.length())
    settings_row(0, 3, "config.txt", config_error, C_WARN);
  else
    settings_row(0, 3, "Prometheus metrics", up ? "http://" + ip + "/metrics" : String("--"), up ? C_ACCENT : C_FAINT);

  settings_row(1, 0, "Uptime", uptime_str(now_s()), C_TEXT);
  String lora_line = lora.isOk() ? String(lora_packets) + " packets" : String("Radio not responding");
  if (lora.isOk() && lora_crc_errors) lora_line += ", " + String(lora_crc_errors) + " damaged";
  settings_row(1, 1, "LoRa", lora_line, lora.isOk() ? C_TEXT : C_RED_TEXT);
  settings_row(1, 2, "Devices", String(soilNodes.count()) + (soilNodes.count() == 1 ? " sensor, " : " sensors, ") + String(relay_count) + (relay_count == 1 ? " relay box" : " relay boxes"), C_TEXT);
  settings_row(1, 3, "Firmware", String(FW_VERSION) + ", " + String(ESP.getFreeHeap() / 1024) + " KB free", C_TEXT);
}

void settings_tap(int x, int y)
{
  if (settings_add_relay.hit(x, y))
  {
    kp_return = PG_SETTINGS;
    page_keypad(KP_RELAY);
  }
  else if (settings_remove_all.hit(x, y))
  {
    page_confirm(CF_REMOVE_ALL, 0, PG_SETTINGS);
  }
}

// ================================================================== keypad

const Rect kp_add_btn = {10, 230, 190, 40};
Rect kp_chip[UNKNOWN_IDS];
int kp_chip_id[UNKNOWN_IDS];
int kp_chip_count = 0;

Rect kp_key_rect(int k)
{
  Rect r = {(int16_t)(212 + (k % 3) * 88), (int16_t)(50 + (k / 3) * 56), 82, 50};
  return r;
}

void page_keypad(KeypadPurpose purpose)
{
  kp_purpose = purpose;
  kp_digits = "";
  page_show(PG_KEYPAD);
}

void draw_keypad_page()
{
  tft.fillScreen(C_BG);
  ui_header(kp_purpose == KP_SOIL ? "Add soil sensor" : "Add relay box", "", 2, false);
  for (int k = 0; k < 12; k++) draw_key(k, false);
  draw_keypad_entry();
}

void draw_key(int k, bool pressed)
{
  Rect r = kp_key_rect(k);
  tft.fillRoundRect(r.x, r.y, r.w, r.h, 8, pressed ? C_TRACK : C_CARD);
  int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
  if (k < 9) text(tft, F_VALUE, C_TEXT, String(k + 1), cx, cy + 9, TX_C);
  else if (k == 9) text(tft, F_BODY, C_MUTED, "Clear", cx, cy + 6, TX_C);
  else if (k == 10) text(tft, F_VALUE, C_TEXT, "0", cx, cy + 9, TX_C);
  else icon_backspace(tft, cx, cy, C_TEXT);
}

// Returns the ID when the digits typed so far make a valid new device, else -1
int kp_validate(String &msg, uint32_t &color)
{
  bool soil = kp_purpose == KP_SOIL;
  color = C_MUTED;
  if (kp_digits.length() == 0)
  {
    msg = "Type the 6-digit ID";
    return -1;
  }
  int id = kp_digits.toInt();
  //Soil sensors are type 01; relays are 03, MOSFET drivers 06
  auto typed = [](const char *prefix) { return String(prefix).startsWith(kp_digits.substring(0, 2)); };
  bool type_ok = soil ? typed("01") : typed("03") || typed("06");
  if (!type_ok)
  {
    msg = soil ? "Soil sensor IDs start with 01" : "Relay box IDs start with 03 or 06";
    color = C_WARN;
    return -1;
  }
  if (kp_digits.length() < 6)
  {
    int left = 6 - kp_digits.length();
    msg = String(left) + (left == 1 ? " more digit" : " more digits");
    return -1;
  }
  bool exists = soil ? soilNodes.find(id) >= 0 : relay_find(id) >= 0;
  if (exists)
  {
    msg = "Already added";
    color = C_RED_TEXT;
    return -1;
  }
  bool full = soil ? soilNodes.count() >= MAX_SENSORS : relay_count >= MAX_RELAYS;
  if (full)
  {
    msg = soil ? "All 8 sensor slots are in use" : "Both relay slots are in use";
    color = C_RED_TEXT;
    return -1;
  }
  msg = soil ? "Valid soil sensor ID" : relay_is_mos(id) ? "Valid MOSFET driver ID" : "Valid relay box ID";
  color = C_VALID;
  return id;
}

void draw_keypad_entry()
{
  tft.fillRect(0, HEADER_H, 206, SCREEN_H - HEADER_H, C_BG);

  //ID display: "01 0004" and a cursor
  tft.fillRoundRect(10, 48, 190, 70, 10, C_CARD);
  text(tft, F_SMALL, C_MUTED, kp_purpose == KP_SOIL ? "Sensor ID" : "Relay box ID", 20, 66, TX_L);
  tft.setFont(F_BIG);
  int advance = tft.textWidth("0") + 2;
  int x = 20;
  for (unsigned i = 0; i < kp_digits.length(); i++)
  {
    if (i == 2) x += 10;
    char d[2] = {kp_digits[i], 0};
    text(tft, F_BIG, C_TEXT, d, x, 104, TX_L);
    x += advance;
  }
  if (kp_digits.length() == 2) x += 10;
  if (kp_digits.length() < 6) tft.fillRect(x + 1, 78, 2, 28, C_ACCENT);

  String msg;
  uint32_t color;
  int id = kp_validate(msg, color);
  if (id >= 0) icon_check_circle(tft, 17, 134, color);
  else if (color != C_MUTED) icon_alert_circle(tft, 17, 134, color);
  text(tft, F_SMALL, color, msg, color == C_MUTED ? 10 : 30, 138, TX_L);

  bool soil = kp_purpose == KP_SOIL;
  text(tft, F_SMALL, C_MUTED, soil ? "It's on the sensor's label." : "It's on the relay box label.", 10, 162, TX_L);

  //Sensors heard on the air that aren't registered yet
  kp_chip_count = 0;
  if (soil)
  {
    int cx = 10;
    for (int i = 0; i < unknown_count && kp_chip_count < 2; i++)
    {
      if (unknown_ids[i] / 10000 != 1 || soilNodes.find(unknown_ids[i]) >= 0) continue;
      if (kp_chip_count == 0) text(tft, F_SMALL, C_MUTED, "Heard nearby, tap to use:", 10, 188, TX_L);
      char label[12];
      snprintf(label, sizeof(label), "ID%06d", unknown_ids[i]);
      int w = pill(tft, cx, 196, 24, label, C_ONLINE_BG, C_ONLINE_TX);
      kp_chip[kp_chip_count] = {(int16_t)cx, 192, (int16_t)w, 32};
      kp_chip_id[kp_chip_count] = unknown_ids[i];
      kp_chip_count++;
      cx += w + 6;
    }
  }

  button(tft, kp_add_btn, soil ? "Add sensor" : "Add relay box", id >= 0 ? C_BUTTON : C_TRACK, id >= 0 ? C_BUTTON_INK : C_FAINT);
}

void keypad_tap(int x, int y)
{
  if (y < HEADER_H && x < 160)
  {
    page_show(kp_return);
    return;
  }

  for (int k = 0; k < 12; k++)
  {
    if (!kp_key_rect(k).hit(x, y)) continue;
    draw_key(k, true);
    if (k < 9 && kp_digits.length() < 6) kp_digits += (char)('1' + k);
    else if (k == 10 && kp_digits.length() < 6) kp_digits += '0';
    else if (k == 9) kp_digits = "";
    else if (k == 11 && kp_digits.length()) kp_digits.remove(kp_digits.length() - 1);
    draw_keypad_entry();
    delay(70);
    draw_key(k, false);
    return;
  }

  for (int i = 0; i < kp_chip_count; i++)
  {
    if (!kp_chip[i].hit(x, y)) continue;
    char d[8];
    snprintf(d, sizeof(d), "%06d", kp_chip_id[i]);
    kp_digits = d;
    draw_keypad_entry();
    return;
  }

  if (kp_add_btn.hit(x, y))
  {
    String msg;
    uint32_t color;
    int id = kp_validate(msg, color);
    if (id < 0) return;

    if (kp_purpose == KP_SOIL)
    {
      soilNodes.addNode(id);
      forget_unknown(id);
      save_config();
      page_show(PG_SENSORS);
    }
    else
    {
      relay_add(id);
      relay_sel = relay_count - 1;
      save_config();
      page_show(PG_RELAYS);
    }
  }
}

// ================================================================== confirm

const Rect confirm_cancel = {80, 196, 150, 42};
const Rect confirm_ok = {250, 196, 150, 42};

void page_confirm(ConfirmKind kind, int index, PageId back)
{
  confirm_kind = kind;
  confirm_index = index;
  confirm_return = back;
  page_show(PG_CONFIRM);
}

void draw_confirm_page()
{
  tft.fillScreen(C_BG);
  tft.fillRoundRect(60, 70, 360, 184, 12, C_CARD);

  String title, line1, line2;
  if (confirm_kind == CF_REMOVE_ALL)
  {
    title = "Remove all devices?";
    line1 = "Every sensor and relay box is removed from";
    line2 = "config.txt. Wi-Fi settings are kept.";
  }
  else if (confirm_kind == CF_REMOVE_SENSOR)
  {
    SoilNode &n = soilNodes.node[confirm_index];
    title = "Remove " + n.displayName() + "?";
    line1 = "It stops showing here and in Prometheus.";
    line2 = "You can add it again later.";
  }
  else
  {
    RelayDevice &r = relays[confirm_index];
    char id[12];
    snprintf(id, sizeof(id), "ID%06d", r.id);
    title = "Remove " + (r.name[0] ? String(r.name) : String(id)) + "?";
    line1 = "The relay box keeps its current state.";
    line2 = "You can add it again later.";
  }

  tft.setFont(F_TITLE);
  text(tft, F_TITLE, C_TEXT, fit(tft, title, 320), SCREEN_W / 2, 112, TX_C);
  text(tft, F_SMALL, C_MUTED, line1, SCREEN_W / 2, 144, TX_C);
  text(tft, F_SMALL, C_MUTED, line2, SCREEN_W / 2, 162, TX_C);
  button(tft, confirm_cancel, "Cancel", C_TRACK, C_TEXT);
  button(tft, confirm_ok, "Remove", C_RED, 0xFFFFFFu);
}

void confirm_tap(int x, int y)
{
  if (confirm_cancel.hit(x, y))
  {
    page_show(confirm_return);
    return;
  }
  if (!confirm_ok.hit(x, y)) return;

  if (confirm_kind == CF_REMOVE_ALL)
  {
    soilNodes.clear();
    relay_count = 0;
    relay_sel = 0;
    save_config();
    page_show(PG_SENSORS);
  }
  else if (confirm_kind == CF_REMOVE_SENSOR)
  {
    soilNodes.remove(confirm_index);
    save_config();
    page_show(PG_SENSORS);
  }
  else
  {
    relay_remove(confirm_index);
    relay_sel = 0;
    relay_waiting = -1;
    relay_next_query = 0;
    save_config();
    page_show(PG_RELAYS);
  }
}
