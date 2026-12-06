#include <Arduino.h>
#include "SoilSensor.hpp"

int SoilNode::defaultDry = DEFAULT_ADC_DRY;
int SoilNode::defaultWet = DEFAULT_ADC_WET;

SoilNode::SoilNode() {
  _name[0] = '\0';
  _dry = 0;
  _wet = 0;
  initialise();
}

int SoilNode::battery() {
  return _battery;
}

float SoilNode::batteryVolts() {
  return _battery * 3.3f / 1024.0f;
}

int SoilNode::batteryBars() {
  float v = batteryVolts();
  if (v >= 3.0f) return 4;
  if (v >= 2.8f) return 3;
  if (v >= 2.6f) return 2;
  if (v >= 2.4f) return 1;
  return 0;
}

bool SoilNode::batteryLow() {
  return _hasData && (_battery < BAT_LOW || batteryBars() <= 1);
}

int SoilNode::moisture() {
  return _moisture;
}

float SoilNode::moisturePercent() {
  int dry = _dry ? _dry : defaultDry;
  int wet = _wet ? _wet : defaultWet;
  if (dry == wet) return 0;
  float pct = (float)(dry - _moisture) * 100.0f / (float)(dry - wet);
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  return pct;
}

float SoilNode::temp() {
  return _temp;
}

float SoilNode::humidity() {
  return _humidity;
}

bool SoilNode::hasData() {
  return _hasData;
}

const char *SoilNode::name() {
  return _name;
}

String SoilNode::displayName() {
  if (_name[0]) return String(_name);
  return getId_str();
}

void SoilNode::setName(const char *n) {
  strlcpy(_name, n ? n : "", sizeof(_name));
}

void SoilNode::setCalibration(int dry, int wet) {
  _dry = dry;
  _wet = wet;
}

int SoilNode::calDry() {
  return _dry;
}

int SoilNode::calWet() {
  return _wet;
}

int SoilNode::rssi() {
  return _rssi;
}

float SoilNode::snr() {
  return _snr;
}

uint32_t SoilNode::lastSeen() {
  return _lastSeen;
}

uint32_t SoilNode::readings() {
  return _readings;
}

bool SoilNode::isStale(uint32_t nowS) {
  return !_hasData || nowS - _lastSeen > STALE_AFTER_S;
}

String SoilNode::getLastUpdate_str() {
  return _lastUpdate;
}

void SoilNode::setLastUpdate_str(String t) {
  _lastUpdate = t;
}

// Returns the text after `key` in `data`, or "" if `key` isn't there
static String fieldAfter(const String &data, const char *key) {
  int index = data.indexOf(key);
  if (index < 0) return "";
  return data.substring(index + strlen(key));
}

bool SoilNode::parseResponse(String text) {
  String adc = fieldAfter(text, " ADC:");
  if (adc.equals("")) return false;

  // toInt()/toFloat() stop at the first character that isn't part of the number
  _moisture = adc.toInt();
  _humidity = fieldAfter(text, " H:").toFloat();
  _temp     = fieldAfter(text, " T:").toFloat();
  _battery  = fieldAfter(text, " BAT:").toInt();
  _hasData  = true;
  return true;
}

void SoilNode::recordReading(uint32_t nowS, int rssi, float snr) {
  _rssi = rssi;
  _snr = snr;
  _lastSeen = nowS;
  _readings++;

  // Shift the history so its last slot is the current half hour
  uint32_t slot = nowS / HIST_SLOT_S;
  if (!_histValid || slot < _histSlot) {
    memset(_hist, HIST_EMPTY, sizeof(_hist));
  } else if (slot > _histSlot) {
    uint32_t shift = slot - _histSlot;
    if (shift >= HIST_LEN) {
      memset(_hist, HIST_EMPTY, sizeof(_hist));
    } else {
      memmove(_hist, _hist + shift, HIST_LEN - shift);
      memset(_hist + HIST_LEN - shift, HIST_EMPTY, shift);
    }
  }
  _histSlot = slot;
  _histValid = true;
  _hist[HIST_LEN - 1] = (uint8_t)(moisturePercent() + 0.5f);
}

uint8_t SoilNode::historyAt(uint32_t slot) {
  if (!_histValid || slot > _histSlot || _histSlot - slot >= HIST_LEN) return HIST_EMPTY;
  return _hist[HIST_LEN - 1 - (_histSlot - slot)];
}

void SoilNode::initialise() {
  _battery    = 0;
  _moisture   = 0;
  _temp       = 0;
  _humidity   = 0;
  _hasData    = false;
  _lastUpdate = "--:--";
  _rssi       = 0;
  _snr        = 0;
  _lastSeen   = 0;
  _readings   = 0;
  _histSlot   = 0;
  _histValid  = false;
  memset(_hist, HIST_EMPTY, sizeof(_hist));
}

int SoilNode::getStatus() {
  if (!_hasData) return ML_NONE;
  if (_moisture > ADC_VDRY) return ML_VDRY;
  if (_moisture > ADC_DRY)  return ML_DRY;
  if (_moisture > ADC_OK)   return ML_OK;
  if (_moisture > ADC_WET)  return ML_WET;
  return ML_SOAK;
}

String SoilNode::getStatus_str() {
  switch (getStatus()) {
    case ML_VDRY:
      return "VDry";
    case ML_DRY:
      return "Dry";
    case ML_OK:
      return "OK";
    case ML_WET:
      return "Wet";
    case ML_SOAK:
      return "Soak";
    default:
      return "None";
  }
}

SoilNodes::SoilNodes() {
  _count=0; //Initialise
}

int SoilNodes::count() {
  return _count;
}

bool SoilNodes::addNode(int id) {
  if (_count >= MAX_SENSORS) return false;
  if (find(id) >= 0) return false;

  node[_count].setNode(id, id / 10000);
  node[_count].setName("");
  node[_count].setCalibration(0, 0);
  node[_count].initialise();
  _count++;
  return true;
}

int SoilNodes::find(int id) {
  for (int i = 0; i < _count; i++) {
    if (node[i].getId() == id) return i;
  }
  return -1;
}

void SoilNodes::remove(int index) {
  if (index < 0 || index >= _count) return;
  for (int i = index; i < _count - 1; i++) node[i] = node[i + 1];
  _count--;
  node[_count].clean();
  node[_count].setName("");
  node[_count].setCalibration(0, 0);
  node[_count].initialise();
}

void SoilNodes::clear() {
  for (int i = 0; i < _count; i++) {
    node[i].clean();
    node[i].setName("");
    node[i].setCalibration(0, 0);
    node[i].initialise();
  }
  _count = 0;
}
