// LoRa packets from soil sensors and relay boxes
//
// Soil sensors send on their own, every ~13 minutes:
//   ID010003 REPLY : SOIL INEDX:0 H:48.85 T:30.50 ADC:896 BAT:1016
// Relay boxes answer a status query (ACT 114) with their four channels, relay 1 last:
//   ID030001 REPLY : RELAY4 0101
//   ID060001 REPLY : MOS4 0808     (MOSFET driver: power levels 0-8)

void handle_packet(const String &packet)
{
  lora_packets++;
  lora_last_packet_s = now_s();
  if (!lora_heard)
  {
    lora_heard = true;
    header_dirty = true;
  }

  if (!packet.startsWith("ID"))
  {
    lora_unknown_packets++;
    return;
  }

  int id = packet.substring(2, 8).toInt();
  int type = id / 10000;
  if (type == 1)
    soil_reply_analyse(packet, id);
  else if (type == RELAY_TYPE_RELAY4 || type == RELAY_TYPE_MOS4)
    relay_reply_analyse(packet, id);
  else
    lora_unknown_packets++;
}

// Remembers a sensor that isn't registered so the Add screen can offer it
void remember_unknown(int id)
{
  for (int i = 0; i < unknown_count; i++)
    if (unknown_ids[i] == id) return;
  sensor_dirty |= DIRTY_UNKNOWN;

  if (unknown_count < UNKNOWN_IDS)
  {
    unknown_ids[unknown_count++] = id;
  }
  else
  {
    for (int i = 0; i < UNKNOWN_IDS - 1; i++) unknown_ids[i] = unknown_ids[i + 1];
    unknown_ids[UNKNOWN_IDS - 1] = id;
  }
}

void forget_unknown(int id)
{
  for (int i = 0; i < unknown_count; i++)
  {
    if (unknown_ids[i] != id) continue;
    for (int j = i; j < unknown_count - 1; j++) unknown_ids[j] = unknown_ids[j + 1];
    unknown_count--;
    return;
  }
}

// Date and time for log lines, or the uptime if NTP hasn't answered yet
String log_timestamp()
{
  char buf[32];
  struct tm t;
  if (time_valid && getLocalTime(&t, 0))
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &t);
  else
    snprintf(buf, sizeof(buf), "uptime %lus", (unsigned long)now_s());
  return String(buf);
}

//data example:
//ID010003 REPLY : SOIL INEDX:0 H:48.85 T:30.50 ADC:896 BAT:1016
//Returns TRUE if a registered soil sensor was updated.
int soil_reply_analyse(const String &data, int id)
{
  int index = soilNodes.find(id);
  if (index < 0)
  {
    Serial.printf("Sensor ID%06d isn't registered, ignored\n", id);
    remember_unknown(id);
    lora_unknown_packets++;
    return FALSE;
  }

  SoilNode &node = soilNodes.node[index];
  if (!node.parseResponse(data))
  {
    Serial.println(F("No soil reading in reply"));
    return FALSE;
  }
  node.recordReading(now_s(), lora.rssi(), lora.snr());
  node.setLastUpdate_str(global_time);
  sensor_dirty |= 1 << index;

  char line[160];
  snprintf(line, sizeof(line), "%s ID%06d H:%.2f T:%.2f ADC:%d BAT:%d RSSI:%d\n",
           log_timestamp().c_str(), id, node.humidity(), node.temp(), node.moisture(), node.battery(), node.rssi());
  appendFile(SD, SOIL_LOG, line);
  return TRUE;
}

void relay_reply_analyse(const String &data, int id)
{
  int index = relay_find(id);
  if (index < 0)
  {
    lora_unknown_packets++;
    return;
  }

  //"RELAY4 0101" or "MOS4 0808"
  String cut_reply = lora.reply_analyse(data);
  if (!cut_reply.startsWith("RELAY4 ") && !cut_reply.startsWith("MOS4 ")) return;

  RelayDevice &r = relays[index];

  //Keep changes the user hasn't sent yet
  bool unsent = relay_has_changes(r);

  //A MOSFET channel at any power level counts as on
  int digits = cut_reply.indexOf(' ') + 1;
  int status = cut_reply.substring(digits, digits + 4).toInt();
  for (int c = 0; c < RELAY_CHANNELS; c++)
  {
    r.state[c] = (status % 10) != 0;
    status /= 10;
  }
  if (!unsent)
    for (int c = 0; c < RELAY_CHANNELS; c++) r.wanted[c] = r.state[c];

  r.hasReply = true;
  r.lastReplyS = now_s();
  r.rssi = lora.rssi();

  if (relay_waiting == index) relay_waiting = -1;
  relay_no_reply = false;
  relay_dirty = true;

  String line = log_timestamp() + " " + data + "\n";
  appendFile(SD, RELAY_LOG, line.c_str());
}

bool relay_has_changes(RelayDevice &r)
{
  if (!r.hasReply) return false;
  for (int c = 0; c < RELAY_CHANNELS; c++)
    if (r.wanted[c] != r.state[c]) return true;
  return false;
}

// Asks a relay box for its channel states; the answer arrives through handle_packet()
void relay_query(int index)
{
  if (index < 0 || index >= relay_count || demo_mode) return;
  char id_str[12];
  snprintf(id_str, sizeof(id_str), "ID%06d", relays[index].id);
  lora.send(lora.command_format(id_str, 114, 0));

  relay_waiting = index;
  relay_wait_until = millis() + RELAY_REPLY_MS;
  relay_no_reply = false;
  relay_dirty = true;
}

// Sends the channel states chosen on screen, then checks they took effect
void relay_send(int index)
{
  if (index < 0 || index >= relay_count || demo_mode) return;
  RelayDevice &r = relays[index];

  //Relay 1 is the last digit. A MOSFET driver takes a power level, so on is 8 (100%).
  const int on_digit = relay_is_mos(r.id) ? 8 : 1;
  int message_param = 0;
  for (int c = RELAY_CHANNELS - 1; c >= 0; c--)
  {
    message_param *= 10;
    message_param += r.wanted[c] ? on_digit : 0;
  }

  char id_str[12];
  snprintf(id_str, sizeof(id_str), "ID%06d", r.id);
  lora.send(lora.command_format(id_str, 2, message_param));

  relay_query_index = index;
  relay_next_query = millis() + 1200;
  relay_dirty = true;
}

// Times out relay queries and runs scheduled ones
void relay_service()
{
  if (relay_waiting >= 0 && (long)(millis() - relay_wait_until) > 0)
  {
    relay_waiting = -1;
    relay_no_reply = true;
    relay_dirty = true;
  }

  if (relay_next_query && relay_waiting < 0 && (long)(millis() - relay_next_query) > 0)
  {
    relay_next_query = 0;
    relay_query(relay_query_index);
  }
}

// Queries a relay soon, unless one is already scheduled or in progress
void relay_schedule_query(int index, unsigned long delay_ms)
{
  if (relay_waiting >= 0 || relay_next_query) return;
  relay_query_index = index;
  relay_next_query = millis() + delay_ms;
  if (relay_next_query == 0) relay_next_query = 1;
}
