// config.txt on the SD card (JSON). Example, with every optional key:
//
// {
//   "title": "Soil sensors",
//   "ssid": "MyWifi",
//   "pwd": "secret",
//   "hostname": "soil-gateway",
//   "ip": "192.168.1.50", "gateway": "192.168.1.1", "subnet": "255.255.255.0", "dns": "192.168.1.1",
//   "timezone": 8,
//   "screenSaver": 20,
//   "adcDry": 880, "adcWet": 480,
//   "soilNodes": [ 10001, {"id": 10003, "name": "Tomatoes", "dry": 900, "wet": 470} ],
//   "relays": [ {"id": 30001, "name": "Garden", "channels": ["Pump", "Drip line", "Sprinkler", "Lights"]} ]
// }
//
// IDs can be numbers (10003) or strings ("010003" or "ID010003").
// "ip" and the keys after it are only needed for a fixed address; leave them out for DHCP.
// "screenSaver" is minutes without a touch before the screen goes dark; 0 turns it off.
// "touchThreshold" (optional) sets how firm a touch must be; lower is more sensitive.
// The controller's own value is printed on the serial port at startup.
// When the screen adds or removes a sensor, only "soilNodes" and "relays" are rewritten.

// Reads an ID written as 10003, "010003" or "ID010003"
int json_id(JsonVariant v)
{
  if (v.is<int>()) return v.as<int>();
  const char *s = v.as<const char *>();
  if (!s) return 0;
  while (*s && !isdigit((unsigned char)*s)) s++;
  return atoi(s);
}

void relay_defaults(RelayDevice &r, int id)
{
  memset(&r, 0, sizeof(r));
  r.id = id;
  for (int c = 0; c < RELAY_CHANNELS; c++)
  {
    snprintf(r.channel[c], CHANNEL_NAME_LEN, relay_is_mos(id) ? "Output %d" : "Relay %d", c + 1);
    r.state[c] = -1;
    r.wanted[c] = 0;
  }
}

bool relay_add(int id)
{
  if (relay_count >= MAX_RELAYS || relay_find(id) >= 0) return false;
  relay_defaults(relays[relay_count], id);
  relay_count++;
  return true;
}

int relay_find(int id)
{
  for (int i = 0; i < relay_count; i++)
    if (relays[i].id == id) return i;
  return -1;
}

void relay_remove(int index)
{
  if (index < 0 || index >= relay_count) return;
  for (int i = index; i < relay_count - 1; i++) relays[i] = relays[i + 1];
  relay_count--;
}

bool parse_ip(JsonVariant v, IPAddress &out)
{
  const char *s = v.as<const char *>();
  return s && out.fromString(s);
}

void load_config(const char *path)
{
  // Setting defaults, used if the file is missing or can't be read
  strlcpy(config.title, "Soil sensors", sizeof(config.title));
  config.ssid[0] = '\0';
  config.pwd[0] = '\0';
  strlcpy(config.hostname, "soil-gateway", sizeof(config.hostname));
  config.staticIp = false;
  soilNodes.clear();
  relay_count = 0;

  Serial.printf("Reading file: %s\n", path);

  if (SD.cardType() != CARD_NONE && !SD.exists(path)) recover_config(path);
  File file = SD.cardType() == CARD_NONE ? File() : SD.open(path);
  if (!file)
  {
    //No card, a card that isn't FAT32, or no file on it
    config_error = SD.cardType() == CARD_NONE ? "SD card not readable" : "Not found on the SD card";
    Serial.println("config.txt: " + config_error);
    import_old_relays();
    return;
  }

  JsonDocument doc;
  DeserializationError error = deserializeJson(doc, file);
  file.close();

  if (error)
  {
    config_error = String("Not valid JSON (") + error.c_str() + ")";
    Serial.println("config.txt: " + config_error);
    import_old_relays();
    return;
  }

  config_loaded = true;
  config_error = "";

  strlcpy(config.title, doc["title"] | "Soil sensors", sizeof(config.title));
  strlcpy(config.ssid, doc["ssid"] | "", sizeof(config.ssid));
  strlcpy(config.pwd, doc["pwd"] | "", sizeof(config.pwd));
  strlcpy(config.hostname, doc["hostname"] | "soil-gateway", sizeof(config.hostname));
  config.timezone = doc["timezone"] | 8;
  config.saverMin = constrain((int)(doc["screenSaver"] | 20), 0, 1440);
  config.touchThreshold = constrain((int)(doc["touchThreshold"] | 0), 0, 255);

  SoilNode::defaultDry = doc["adcDry"] | DEFAULT_ADC_DRY;
  SoilNode::defaultWet = doc["adcWet"] | DEFAULT_ADC_WET;

  if (parse_ip(doc["ip"], config.ip) && parse_ip(doc["gateway"], config.gateway))
  {
    config.staticIp = true;
    if (!parse_ip(doc["subnet"], config.subnet)) config.subnet = IPAddress(255, 255, 255, 0);
    if (!parse_ip(doc["dns"], config.dns)) config.dns = config.gateway;
  }

  for (JsonVariant v : doc["soilNodes"].as<JsonArray>())
  {
    bool isObject = v.is<JsonObject>();
    int id = isObject ? json_id(v["id"]) : json_id(v);
    if (id <= 0 || !soilNodes.addNode(id)) continue;

    SoilNode &node = soilNodes.node[soilNodes.count() - 1];
    if (isObject)
    {
      node.setName(v["name"] | "");
      node.setCalibration(v["dry"] | 0, v["wet"] | 0);
    }
  }

  if (doc["relays"].is<JsonArray>())
  {
    for (JsonVariant v : doc["relays"].as<JsonArray>())
    {
      bool isObject = v.is<JsonObject>();
      int id = isObject ? json_id(v["id"]) : json_id(v);
      if (id <= 0 || !relay_add(id)) continue;

      RelayDevice &r = relays[relay_count - 1];
      if (isObject)
      {
        strlcpy(r.name, v["name"] | "", sizeof(r.name));
        JsonArray names = v["channels"].as<JsonArray>();
        for (int c = 0; c < RELAY_CHANNELS && c < (int)names.size(); c++)
        {
          const char *n = names[c] | "";
          if (n[0]) strlcpy(r.channel[c], n, CHANNEL_NAME_LEN);
        }
      }
    }
  }
  else
  {
    import_old_relays();
  }

  Serial.printf("Config: %d sensors, %d relays, Wi-Fi \"%s\"\n", soilNodes.count(), relay_count, config.ssid);
}

// A save cut short by a reset or power loss can leave the new file as config.tmp,
// or the previous one as config.old. Puts back whichever one is valid JSON.
bool recover_config(const char *path)
{
  const char *candidates[] = {CONFIG_TMP, CONFIG_OLD};
  for (const char *c : candidates)
  {
    if (!SD.exists(c)) continue;
    File f = SD.open(c);
    if (!f) continue;
    JsonDocument doc;
    bool valid = !deserializeJson(doc, f);
    f.close();
    if (valid && SD.rename(c, path))
    {
      Serial.printf("config.txt: recovered from %s\n", c);
      return true;
    }
    Serial.printf("config.txt: %s is %s\n", c, valid ? "valid but couldn't be renamed" : "not valid JSON");
  }
  return false;
}

// Older firmware kept relay IDs in /mos.txt as "30001;"
void import_old_relays()
{
  int ids[MAX_RELAYS];
  int n = read_nodes_id(SD, RELAY_FILE, ids, MAX_RELAYS);
  for (int i = 0; i < n; i++) relay_add(ids[i]);
}

// Writes the sensor and relay lists back to config.txt, keeping every other key
bool save_config()
{
  if (demo_mode)
  {
    Serial.println(F("Demo mode: config.txt not changed"));
    return false;
  }

  JsonDocument doc;

  if (config_loaded)
  {
    File in = SD.open(CONFIG_FILE);
    if (in)
    {
      deserializeJson(doc, in);
      in.close();
    }
  }
  else
  {
    // Don't lose a file we couldn't read: it may hold the Wi-Fi password
    if (SD.exists(CONFIG_FILE))
    {
      SD.remove(CONFIG_BAD);
      SD.rename(CONFIG_FILE, CONFIG_BAD);
      Serial.println(F("Kept the unreadable config.txt as config.bad"));
    }
    doc["title"] = config.title;
    doc["ssid"] = config.ssid;
    doc["pwd"] = config.pwd;
  }

  JsonArray sensors = doc["soilNodes"].to<JsonArray>();
  for (int i = 0; i < soilNodes.count(); i++)
  {
    SoilNode &node = soilNodes.node[i];
    if (node.name()[0] || node.calDry() || node.calWet())
    {
      JsonObject o = sensors.add<JsonObject>();
      o["id"] = node.getId();
      if (node.name()[0]) o["name"] = node.name();
      if (node.calDry()) o["dry"] = node.calDry();
      if (node.calWet()) o["wet"] = node.calWet();
    }
    else
    {
      sensors.add(node.getId());
    }
  }

  JsonArray relayArray = doc["relays"].to<JsonArray>();
  for (int i = 0; i < relay_count; i++)
  {
    RelayDevice &r = relays[i];
    JsonObject o = relayArray.add<JsonObject>();
    o["id"] = r.id;
    if (r.name[0]) o["name"] = r.name;
    JsonArray names = o["channels"].to<JsonArray>();
    for (int c = 0; c < RELAY_CHANNELS; c++) names.add(r.channel[c]);
  }

  File out = SD.open(CONFIG_TMP, FILE_WRITE);
  if (!out)
  {
    Serial.println(F("Failed to create file"));
    return false;
  }
  size_t written = serializeJsonPretty(doc, out);
  out.close();
  if (written == 0)
  {
    Serial.println(F("Failed to write to file"));
    SD.remove(CONFIG_TMP);
    return false;
  }

  //Swap the new file in without ever leaving the card without a config.txt
  SD.remove(CONFIG_OLD);
  bool had_file = SD.exists(CONFIG_FILE);
  if (had_file && !SD.rename(CONFIG_FILE, CONFIG_OLD))
  {
    Serial.println(F("config.txt: couldn't move the old file aside, not saved"));
    SD.remove(CONFIG_TMP);
    return false;
  }
  if (!SD.rename(CONFIG_TMP, CONFIG_FILE))
  {
    Serial.println(F("config.txt: couldn't rename config.tmp, kept the old file"));
    if (had_file) SD.rename(CONFIG_OLD, CONFIG_FILE);
    return false;
  }
  if (had_file) SD.remove(CONFIG_OLD);
  Serial.printf("config.txt saved: %d sensors, %d relays\n", soilNodes.count(), relay_count);

  //The relay list lives in config.txt now
  if (SD.exists(RELAY_FILE)) SD.remove(RELAY_FILE);

  config_loaded = true;
  config_error = "";
  return true;
}

//Load relay IDs from the old /mos.txt
int read_nodes_id(fs::FS &fs, const char *path, int *node_id_list, int list_len)
{
  int node_num = 0;

  File file = fs.open(path);
  if (!file) return 0;

  String msg = "";
  while (file.available() && node_num < list_len)
  {
    char c = file.read();
    if (c == ';')
    {
      int id = msg.toInt();
      if (id > 0) node_id_list[node_num++] = id;
      msg = "";
    }
    else if (c != '\r' && c != '\n')
    {
      msg += c;
    }
  }
  file.close();

  return node_num;
}
