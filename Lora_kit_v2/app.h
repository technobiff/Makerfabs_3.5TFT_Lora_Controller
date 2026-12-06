// Shared types, limits and theme for the LoRa soil gateway
#ifndef APP_H
#define APP_H

#include <Arduino.h>

#define FW_VERSION "2.1"

// ---------------------------------------------------------------- limits
#define MAX_RELAYS        2
#define RELAY_CHANNELS    4
#define NAME_LEN          24
#define CHANNEL_NAME_LEN  16
#define UNKNOWN_IDS       4      // unregistered sensors remembered for quick add

#define STALE_AFTER_S     (60 * 60)  // a sensor with no reading for an hour is shown as offline
#define LORA_ACTIVE_S     (30 * 60)  // LoRa dot stays green this long after the last packet
#define RELAY_REPLY_MS    3000       // how long to wait for a relay to answer

// Default soil calibration (raw ADC). Override with "adcDry"/"adcWet" in config.txt,
// or per sensor with "dry"/"wet".
#define DEFAULT_ADC_DRY   880
#define DEFAULT_ADC_WET   480

// ---------------------------------------------------------------- theme (RGB888)
static constexpr uint32_t C_BG         = 0x0F172Au;
static constexpr uint32_t C_BAR        = 0x0B1220u;  // header and nav background
static constexpr uint32_t C_LINE       = 0x1E293Bu;
static constexpr uint32_t C_CARD       = 0x1E293Bu;
static constexpr uint32_t C_CARD_DIM   = 0x172033u;
static constexpr uint32_t C_TRACK      = 0x334155u;
static constexpr uint32_t C_TEXT       = 0xE2E8F0u;
static constexpr uint32_t C_MUTED      = 0x94A3B8u;
static constexpr uint32_t C_FAINT      = 0x64748Bu;
static constexpr uint32_t C_GHOST      = 0x475569u;
static constexpr uint32_t C_ACCENT     = 0x2DD4BFu;
static constexpr uint32_t C_BUTTON     = 0x14B8A6u;
static constexpr uint32_t C_BUTTON_INK = 0x042F2Eu;
static constexpr uint32_t C_ON         = 0x0F766Eu;
static constexpr uint32_t C_ON_SUB     = 0x99F6E4u;
static constexpr uint32_t C_ONLINE_BG  = 0x134E4Au;
static constexpr uint32_t C_ONLINE_TX  = 0x5EEAD4u;
static constexpr uint32_t C_GOOD       = 0x22C55Eu;
static constexpr uint32_t C_VALID      = 0x86EFACu;
static constexpr uint32_t C_RED        = 0xEF4444u;
static constexpr uint32_t C_RED_TEXT   = 0xFCA5A5u;
static constexpr uint32_t C_DANGER_BG  = 0x7F1D1Du;
static constexpr uint32_t C_OK_BAND    = 0x1A3836u;  // OK range shading on the trend chart

static constexpr uint32_t C_WARN       = 0xFCD34Du;

// ---------------------------------------------------------------- layout
#define SCREEN_W   480
#define SCREEN_H   320
#define HEADER_H   40
#define NAV_Y      280
#define CARD_W     110
#define CARD_H     108
#define GRID_X     8
#define GRID_Y     48
#define GRID_GAP   8

struct StatusStyle {
  uint32_t bar;
  uint32_t pillBg;
  uint32_t pillText;
  const char *label;
};

// ---------------------------------------------------------------- pages
enum PageId : uint8_t {
  PG_SENSORS,
  PG_DETAIL,
  PG_RELAYS,
  PG_SETTINGS,
  PG_KEYPAD,
  PG_CONFIRM,
};

enum ConfirmKind : uint8_t {
  CF_REMOVE_ALL,
  CF_REMOVE_SENSOR,
  CF_REMOVE_RELAY,
};

#define DIRTY_UNKNOWN 0x8000   // sensor_dirty bit: an unregistered sensor was heard

enum KeypadPurpose : uint8_t {
  KP_SOIL,
  KP_RELAY,
};

struct Rect {
  int16_t x, y, w, h;
  bool hit(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

// ---------------------------------------------------------------- relays
struct RelayDevice {
  int id;
  char name[NAME_LEN];
  char channel[RELAY_CHANNELS][CHANNEL_NAME_LEN];
  int8_t state[RELAY_CHANNELS];    // last state the relay reported: -1 unknown, 0 off, 1 on
  int8_t wanted[RELAY_CHANNELS];   // state chosen on screen, sent with "Send changes"
  bool hasReply;
  uint32_t lastReplyS;             // uptime seconds of the last reply
  int16_t rssi;
};

// Two kinds of box go on the Relays page. They take the same LoRa commands and reply
// in the same format, with channel 1 as the last digit:
//   ID03xxxx  Makerfabs LoRa 4-channel relay       replies "RELAY4 0101", each digit 0 or 1
//   ID06xxxx  Makerfabs LoRa 4-channel MOSFET driver replies "MOS4 0808", each digit a power
//             level 0-8 in eighths. The gateway switches its channels fully on (8) or off.
#define RELAY_TYPE_RELAY4 3
#define RELAY_TYPE_MOS4   6
inline bool relay_type_ok(int id) { return id / 10000 == RELAY_TYPE_RELAY4 || id / 10000 == RELAY_TYPE_MOS4; }
inline bool relay_is_mos(int id) { return id / 10000 == RELAY_TYPE_MOS4; }

#endif
