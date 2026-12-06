// Class file for Soil Sensor Objects

#ifndef SoilSensor_hpp
#define SoilSensor_hpp
#include "Arduino.h"
#include "LoraNode.h"
#include "app.h"

#define MAX_SENSORS 8

// Moisture status codes returned by SoilNode::getStatus()
#define ML_NONE  0   // No reading received yet
#define ML_SOAK  1
#define ML_WET   2
#define ML_OK    3
#define ML_DRY   4
#define ML_VDRY  5

// Raw ADC thresholds: a higher reading means drier soil
#define ADC_VDRY 780
#define ADC_DRY  750
#define ADC_OK   680
#define ADC_WET  600

// Battery readings below this are reported as low
#define BAT_LOW  500

// Moisture history: 48 half-hour slots = the last 24 hours
#define HIST_LEN     48
#define HIST_SLOT_S  (30 * 60)
#define HIST_EMPTY   255

class SoilNode:public LoraNode {

public:
    SoilNode();

    // Calibration used when a sensor has no "dry"/"wet" of its own
    static int defaultDry;
    static int defaultWet;

    int battery();          // Raw battery reading from the sensor
    float batteryVolts();   // Same conversion the sensor firmware uses: raw * 3.3 / 1024
    int batteryBars();      // 0-4, for the battery icon
    bool batteryLow();
    int moisture();         // Raw ADC reading
    float moisturePercent();// 0 = dry calibration point, 100 = wet
    float temp();           // Air temperature from the sensor's AHT10
    float humidity();       // Air humidity from the sensor's AHT10
    bool hasData();
    int getStatus();

    const char *name();
    String displayName();   // Name, or the ID when there's no name
    void setName(const char *n);
    void setCalibration(int dry, int wet);
    int calDry();           // 0 when using the default
    int calWet();

    // Signal and timing of the last reading
    int rssi();
    float snr();
    uint32_t lastSeen();    // Uptime seconds of the last reading
    uint32_t readings();    // Readings received since boot
    bool isStale(uint32_t nowS);

    String getStatus_str();
    String getLastUpdate_str();
    void setLastUpdate_str(String t);

    // Parse a reply like:
    //   ID010003 REPLY : SOIL INEDX:0 H:48.85 T:30.50 ADC:896 BAT:1016
    // Returns false if the reply has no ADC reading.
    bool parseResponse(String);
    // Call after a successful parseResponse to record signal, time and history
    void recordReading(uint32_t nowS, int rssi, float snr);

    // Moisture % for a half-hour slot (uptime / HIST_SLOT_S), or HIST_EMPTY
    uint8_t historyAt(uint32_t slot);

    void initialise();      // Clears readings and history, keeps name and calibration

private:
    int     _battery;
    int     _moisture;
    float   _temp;
    float   _humidity;
    bool    _hasData;
    String  _lastUpdate;

    char     _name[NAME_LEN];
    int16_t  _dry;
    int16_t  _wet;
    int16_t  _rssi;
    float    _snr;
    uint32_t _lastSeen;
    uint32_t _readings;
    uint8_t  _hist[HIST_LEN];
    uint32_t _histSlot;     // Slot of _hist[HIST_LEN - 1]
    bool     _histValid;
};

class SoilNodes {

public:
    SoilNodes();
    SoilNode node[MAX_SENSORS];
    int count();

    // Adds a sensor; returns false if the list is full or the ID is already added
    bool addNode(int id);
    // Returns the index of the sensor with this ID, or -1
    int find(int id);
    // Removes one sensor, keeping the order of the rest
    void remove(int index);
    // Removes every sensor
    void clear();

private:
    int     _count;
};

#endif
