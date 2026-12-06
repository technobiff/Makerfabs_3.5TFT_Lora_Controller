// HTTP server
//   GET /metrics   Prometheus text exposition format
//   GET / or /json Sensor readings as JSON (the format older firmware served)

#define HTTP_TIMEOUT 1500

void web_poll()
{
  if (!server_started || WiFi.status() != WL_CONNECTED) return;
  WiFiClient client = server.accept();
  if (client) serve_http_client(client);
}

void serve_http_client(WiFiClient &client)
{
  // Read the request line, then skip headers up to the blank line
  String request_line;
  bool first_line = true;
  bool line_blank = true;
  bool complete = false;
  unsigned long start = millis();

  while (client.connected() && millis() - start < HTTP_TIMEOUT)
  {
    if (!client.available())
    {
      delay(1);
      continue;
    }
    char c = client.read();
    if (first_line)
    {
      if (c == '\n') first_line = false;
      else if (c != '\r' && request_line.length() < 200) request_line += c;
    }
    if (c == '\n')
    {
      if (line_blank)
      {
        complete = true;
        break;
      }
      line_blank = true;
    }
    else if (c != '\r')
    {
      line_blank = false;
    }
  }

  if (!complete)
  {
    client.stop();
    return;
  }

  // "GET /metrics HTTP/1.1" -> "/metrics"
  String path = "/";
  int sp1 = request_line.indexOf(' ');
  int sp2 = request_line.indexOf(' ', sp1 + 1);
  if (sp1 > 0 && sp2 > sp1) path = request_line.substring(sp1 + 1, sp2);
  int query = path.indexOf('?');
  if (query >= 0) path = path.substring(0, query);

  Serial.printf("HTTP %s from %s\n", request_line.c_str(), client.remoteIP().toString().c_str());

  if (!request_line.startsWith("GET ") && !request_line.startsWith("HEAD "))
    http_reply(client, 405, "text/plain", "Only GET is supported\n");
  else if (path == "/metrics")
    http_reply(client, 200, "text/plain; version=0.0.4; charset=utf-8", build_metrics());
  else if (path == "/" || path == "/json")
    http_reply(client, 200, "application/json", build_json());
  else
    http_reply(client, 404, "text/plain", "Not found. Try /metrics or /json\n");

  client.stop();
}

void http_reply(WiFiClient &client, int code, const char *type, const String &body)
{
  const char *reason = code == 200 ? "OK" : code == 404 ? "Not Found" : "Method Not Allowed";
  client.printf("HTTP/1.1 %d %s\r\n", code, reason);
  client.printf("Content-Type: %s\r\n", type);
  client.printf("Content-Length: %u\r\n", (unsigned)body.length());
  client.print(F("Cache-Control: no-store\r\nConnection: close\r\n\r\n"));

  // Write in pieces; a full TCP buffer makes write() return short
  const uint8_t *p = (const uint8_t *)body.c_str();
  size_t left = body.length();
  unsigned long start = millis();
  while (left > 0 && client.connected() && millis() - start < 3000)
  {
    size_t n = client.write(p, left > 1024 ? 1024 : left);
    if (n == 0)
    {
      delay(2);
      continue;
    }
    p += n;
    left -= n;
  }
}

// ------------------------------------------------------------------ Prometheus

static void prom_help(String &o, const char *name, const char *type, const char *help)
{
  o += "# HELP ";
  o += name;
  o += ' ';
  o += help;
  o += "\n# TYPE ";
  o += name;
  o += ' ';
  o += type;
  o += '\n';
}

// Label values escape backslash, double quote and newline
static void prom_escape(String &o, const char *s)
{
  for (; *s; s++)
  {
    if (*s == '\\') o += "\\\\";
    else if (*s == '"') o += "\\\"";
    else if (*s == '\n') o += "\\n";
    else o += *s;
  }
}

static void prom_soil_sample(String &o, const char *name, SoilNode &n, const String &value)
{
  char id[8];
  snprintf(id, sizeof(id), "%06d", n.getId());
  o += name;
  o += "{id=\"";
  o += id;
  o += "\",name=\"";
  prom_escape(o, n.displayName().c_str());
  o += "\"} ";
  o += value;
  o += '\n';
}

enum SoilMetric {
  SM_PERCENT, SM_ADC, SM_STATUS, SM_TEMP, SM_HUMIDITY, SM_BAT_V, SM_BAT_RAW, SM_RSSI, SM_SNR, SM_AGE,
  SM_ONLINE, SM_READINGS, SM_COUNT
};

struct MetricDef {
  const char *name;
  const char *type;
  const char *help;
  bool needsData;   // Only sensors that have sent a reading get this metric
};

static const MetricDef soil_metrics[SM_COUNT] = {
  {"soil_moisture_percent", "gauge", "Soil moisture from the calibrated ADC reading (0 = dry, 100 = wet)", true},
  {"soil_moisture_adc", "gauge", "Raw soil moisture ADC reading (higher is drier)", true},
  {"soil_status", "gauge", "Moisture status: 1 soaked, 2 wet, 3 OK, 4 dry, 5 very dry", true},
  {"soil_air_temperature_celsius", "gauge", "Air temperature at the sensor (AHT10)", true},
  {"soil_air_humidity_percent", "gauge", "Air relative humidity at the sensor (AHT10)", true},
  {"soil_battery_volts", "gauge", "Sensor battery voltage (raw * 3.3 / 1024)", true},
  {"soil_battery_raw", "gauge", "Raw battery ADC reading from the sensor", true},
  {"soil_rssi_dbm", "gauge", "LoRa signal strength of the last reading", true},
  {"soil_snr_db", "gauge", "LoRa signal-to-noise ratio of the last reading", true},
  {"soil_last_seen_seconds", "gauge", "Seconds since the last reading", true},
  {"soil_sensor_online", "gauge", "1 if the sensor has sent a reading in the last hour", false},
  {"soil_readings_total", "counter", "Readings received since the gateway started", false},
};

static String soil_metric_value(int m, SoilNode &n, uint32_t now)
{
  switch (m)
  {
    case SM_PERCENT:  return String(n.moisturePercent(), 1);
    case SM_ADC:      return String(n.moisture());
    case SM_STATUS:   return String(n.getStatus());
    case SM_TEMP:     return String(n.temp(), 2);
    case SM_HUMIDITY: return String(n.humidity(), 2);
    case SM_BAT_V:    return String(n.batteryVolts(), 3);
    case SM_BAT_RAW:  return String(n.battery());
    case SM_RSSI:     return String(n.rssi());
    case SM_SNR:      return String(n.snr(), 1);
    case SM_AGE:      return String(now - n.lastSeen());
    case SM_ONLINE:   return n.isStale(now) ? "0" : "1";
    case SM_READINGS: return String(n.readings());
  }
  return "0";
}

String build_metrics()
{
  String o;
  o.reserve(9000);
  uint32_t now = now_s();

  for (int m = 0; m < SM_COUNT; m++)
  {
    const MetricDef &def = soil_metrics[m];
    bool any = false;
    for (int i = 0; i < soilNodes.count(); i++)
    {
      SoilNode &n = soilNodes.node[i];
      if (def.needsData && !n.hasData()) continue;
      if (!any)
      {
        prom_help(o, def.name, def.type, def.help);
        any = true;
      }
      prom_soil_sample(o, def.name, n, soil_metric_value(m, n, now));
    }
  }

  // Relay channels, once the relay box has answered
  bool any_relay = false;
  for (int i = 0; i < relay_count; i++)
  {
    RelayDevice &r = relays[i];
    if (!r.hasReply) continue;
    if (!any_relay)
    {
      prom_help(o, "relay_channel_on", "gauge", "1 if the relay channel is on, as last reported by the relay box");
      any_relay = true;
    }
    char id[8];
    snprintf(id, sizeof(id), "%06d", r.id);
    for (int c = 0; c < RELAY_CHANNELS; c++)
    {
      o += "relay_channel_on{id=\"";
      o += id;
      o += "\",device=\"";
      prom_escape(o, r.name[0] ? r.name : (String("ID") + id).c_str());
      o += "\",channel=\"";
      o += String(c + 1);
      o += "\",name=\"";
      prom_escape(o, r.channel[c]);
      o += "\"} ";
      o += r.state[c] > 0 ? "1" : "0";
      o += '\n';
    }
  }
  if (any_relay)
  {
    prom_help(o, "relay_last_reply_seconds", "gauge", "Seconds since the relay box last answered");
    for (int i = 0; i < relay_count; i++)
    {
      RelayDevice &r = relays[i];
      if (!r.hasReply) continue;
      char id[8];
      snprintf(id, sizeof(id), "%06d", r.id);
      o += "relay_last_reply_seconds{id=\"";
      o += id;
      o += "\",device=\"";
      prom_escape(o, r.name[0] ? r.name : (String("ID") + id).c_str());
      o += "\"} ";
      o += String(now - r.lastReplyS);
      o += '\n';
    }
  }

  // The gateway itself
  prom_help(o, "gateway_info", "gauge", "Gateway firmware version and address");
  o += "gateway_info{version=\"" FW_VERSION "\",ip=\"";
  o += WiFi.localIP().toString();
  o += "\",hostname=\"";
  prom_escape(o, config.hostname);
  o += "\"} 1\n";

  prom_help(o, "gateway_uptime_seconds", "gauge", "Seconds since the gateway started");
  o += "gateway_uptime_seconds " + String(now) + "\n";

  prom_help(o, "gateway_wifi_rssi_dbm", "gauge", "Wi-Fi signal strength at the gateway");
  o += "gateway_wifi_rssi_dbm " + String(WiFi.RSSI()) + "\n";

  prom_help(o, "gateway_free_heap_bytes", "gauge", "Free memory on the gateway");
  o += "gateway_free_heap_bytes " + String(ESP.getFreeHeap()) + "\n";

  prom_help(o, "gateway_lora_packets_total", "counter", "LoRa packets received");
  o += "gateway_lora_packets_total " + String(lora_packets) + "\n";

  prom_help(o, "gateway_lora_crc_errors_total", "counter", "Damaged LoRa packets");
  o += "gateway_lora_crc_errors_total " + String(lora_crc_errors) + "\n";

  prom_help(o, "gateway_lora_unknown_packets_total", "counter", "LoRa packets from devices that aren't registered");
  o += "gateway_lora_unknown_packets_total " + String(lora_unknown_packets) + "\n";

  prom_help(o, "gateway_lora_up", "gauge", "1 if the LoRa radio started");
  o += String("gateway_lora_up ") + (lora.isOk() ? "1" : "0") + "\n";

  prom_help(o, "gateway_sensors_registered", "gauge", "Soil sensors in config.txt");
  o += "gateway_sensors_registered " + String(soilNodes.count()) + "\n";

  return o;
}

// ------------------------------------------------------------------ JSON

String build_json()
{
  JsonDocument doc;
  uint32_t now = now_s();

  JsonArray soilSensorArray = doc["soilNodes"].to<JsonArray>();
  for (int i = 0; i < soilNodes.count(); i++)
  {
    SoilNode &node = soilNodes.node[i];
    JsonObject sensor = soilSensorArray.add<JsonObject>();
    sensor["id"] = node.getId();
    sensor["name"] = node.displayName();
    sensor["status"] = node.getStatus_str();
    if (node.hasData())
    {
      sensor["moisturePercent"] = serialized(String(node.moisturePercent(), 1));
      sensor["humidity"] = node.humidity();
      sensor["temperature"] = node.temp();
      sensor["adc"] = node.moisture();
      sensor["battery"] = node.battery();
      sensor["batteryVolts"] = serialized(String(node.batteryVolts(), 3));
      sensor["rssi"] = node.rssi();
      sensor["lastUpdate"] = node.getLastUpdate_str();
      sensor["secondsSinceUpdate"] = now - node.lastSeen();
    }
  }

  JsonArray relayArray = doc["relays"].to<JsonArray>();
  for (int i = 0; i < relay_count; i++)
  {
    RelayDevice &r = relays[i];
    JsonObject o = relayArray.add<JsonObject>();
    o["id"] = r.id;
    o["name"] = r.name;
    if (r.hasReply)
    {
      JsonArray ch = o["channels"].to<JsonArray>();
      for (int c = 0; c < RELAY_CHANNELS; c++)
      {
        JsonObject co = ch.add<JsonObject>();
        co["name"] = r.channel[c];
        co["on"] = r.state[c] > 0;
      }
      o["secondsSinceReply"] = now - r.lastReplyS;
    }
  }

  String out;
  serializeJsonPretty(doc, out);
  return out;
}
