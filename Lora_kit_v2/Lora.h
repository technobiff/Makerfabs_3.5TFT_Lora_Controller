#ifndef _Lora_H_
#define _Lora_H_

#include <arduino.h>
#include <RadioLib.h>

#include "makerfabs_pin.h"

// Interrupt-driven LoRa link: the radio listens continuously and flags each
// packet, so nothing is missed while the screen is being drawn.
class Lora
{
private:
    SX1276 *radio;
    bool ok;
    int16_t lastRssi;
    float lastSnr;

public:
    Lora(SX1276 *radio);

    // Returns false if the radio didn't respond
    bool init();
    bool isOk();

    // Returns true and sets `packet` when a packet has arrived since the last call.
    // `crcError` is set when a packet arrived but was damaged.
    bool poll(String &packet, bool &crcError);
    int rssi();     // Of the last packet returned by poll()
    float snr();

    // Sends a command and goes back to listening
    void send(String command);

    String reply_analyse(String reply);
    String command_format(String id, int act, int param);
};

#endif
