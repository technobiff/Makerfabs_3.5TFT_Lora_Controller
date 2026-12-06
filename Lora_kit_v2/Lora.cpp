#include "Lora.h"
#define SX127X_SYNC_WORD 0x12

// Set from the radio's DIO0 interrupt when a packet has been received
static volatile bool packetFlag = false;

static void IRAM_ATTR onPacket(void)
{
    packetFlag = true;
}

Lora::Lora(SX1276 *radio)
{
    this->radio = radio;
    this->ok = false;
    this->lastRssi = 0;
    this->lastSnr = 0;
}

bool Lora::init()
{
    int state = this->radio->begin(FREQUENCY, BANDWIDTH, SPREADING_FACTOR, CODING_RATE, SX127X_SYNC_WORD, OUTPUT_POWER, PREAMBLE_LEN, GAIN);
    if (state != RADIOLIB_ERR_NONE)
    {
        Serial.print(F("LoRa init failed, code "));
        Serial.println(state);
        ok = false;
        return false;
    }

    this->radio->setPacketReceivedAction(onPacket);
    state = this->radio->startReceive();
    if (state != RADIOLIB_ERR_NONE)
    {
        Serial.print(F("LoRa listen failed, code "));
        Serial.println(state);
        ok = false;
        return false;
    }

    Serial.println(F("Lora init success!"));
    ok = true;
    return true;
}

bool Lora::isOk()
{
    return ok;
}

bool Lora::poll(String &packet, bool &crcError)
{
    crcError = false;
    if (!ok || !packetFlag)
        return false;
    packetFlag = false;

    int state = this->radio->readData(packet);
    lastRssi = (int16_t)this->radio->getRSSI();
    lastSnr = this->radio->getSNR();

    if (state == RADIOLIB_ERR_NONE)
    {
        Serial.printf("[LoRa] %s  (RSSI %d dBm, SNR %.1f dB)\n", packet.c_str(), lastRssi, lastSnr);
        return true;
    }

    // Sensors built with older RadioLib send without a payload CRC. RadioLib 6 reports
    // those as a damaged header, but the payload is intact, so accept ones that look like ours.
    if (state == RADIOLIB_ERR_LORA_HEADER_DAMAGED && packet.startsWith("ID"))
    {
        Serial.printf("[LoRa] %s  (no CRC, RSSI %d dBm, SNR %.1f dB)\n", packet.c_str(), lastRssi, lastSnr);
        return true;
    }

    //Show what arrived, with unprintable bytes as dots
    String shown;
    for (unsigned int i = 0; i < packet.length() && i < 80; i++)
    {
        char c = packet[i];
        shown += (c >= 32 && c < 127) ? c : '.';
    }
    const char *what = state == RADIOLIB_ERR_CRC_MISMATCH         ? "CRC error"
                       : state == RADIOLIB_ERR_LORA_HEADER_DAMAGED ? "Damaged header"
                                                                   : "Read failed";
    Serial.printf("[LoRa] %s, code %d, %u bytes, RSSI %d dBm, SNR %.1f dB: %s\n",
                  what, state, packet.length(), lastRssi, lastSnr, shown.c_str());
    crcError = true;
    return false;
}

int Lora::rssi()
{
    return lastRssi;
}

float Lora::snr()
{
    return lastSnr;
}

void Lora::send(String command)
{
    if (!ok)
        return;
    Serial.print(F("[LoRa] Send "));
    Serial.println(command);
    this->radio->transmit(command);

    // DIO0 also rises when the transmission finishes; that isn't a packet
    packetFlag = false;
    this->radio->startReceive();
}

//Command format like:
//  ID000123ACT114PARAM012345
String Lora::command_format(String id, int act, int param)
{

    String lora_str = id;
    char act_param[20];
    sprintf(act_param, "ACT%03dPARAM%06d", act, param);
    lora_str += act_param;

    return lora_str;
}

//Relay always like:
//  ID000004 REPLY : DIM 0

String Lora::reply_analyse(String reply)
{
    int index = 0;
    index = reply.indexOf("REPLY");
    return reply.substring(index + 8);
}
