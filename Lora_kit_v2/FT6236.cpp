#include "FT6236.h"

int readTouchReg(int reg)
{
    int data = 0;
    Wire.beginTransmission(TOUCH_I2C_ADD);
    Wire.write(reg);
    Wire.endTransmission();
    Wire.requestFrom(TOUCH_I2C_ADD, 1);
    if (Wire.available())
    {
        data = Wire.read();
    }
    return data;
}

void writeTouchReg(int reg, int value)
{
    Wire.beginTransmission(TOUCH_I2C_ADD);
    Wire.write(reg);
    Wire.write(value);
    Wire.endTransmission();
}

int getTouchPointX()
{
    int XL = 0;
    int XH = 0;

    XH = readTouchReg(TOUCH_REG_XH);
    //Serial.println(XH >> 6,HEX);
    if (XH >> 6 == 1)
        return -1;
    XL = readTouchReg(TOUCH_REG_XL);

    return ((XH & 0x0F) << 8) | XL;
}

int getTouchPointY()
{
    int YL = 0;
    int YH = 0;

    YH = readTouchReg(TOUCH_REG_YH);
    YL = readTouchReg(TOUCH_REG_YL);

    return ((YH & 0x0F) << 8) | YL;
}

void ft6236_init()
{
    Wire.begin(I2C_SDA, I2C_SCL);
    byte error, address;

    Wire.beginTransmission(TOUCH_I2C_ADD);
    error = Wire.endTransmission();

    if (error == 0)
    {
        Serial.print("I2C device found at address 0x");
        Serial.print(TOUCH_I2C_ADD, HEX);
        Serial.println("  !");
        ft6236_print_settings();

        //Stay in active mode. In monitor mode the panel is scanned less often, so the
        //first tap after a quiet spell (such as the one that wakes the screen saver)
        //can be missed or need a firmer press.
        writeTouchReg(TOUCH_REG_CTRL, 0);
    }
    else if (error == 4)
    {
        Serial.print("Unknown error at address 0x");
        Serial.println(TOUCH_I2C_ADD, HEX);
    }
}

void ft6236_print_settings()
{
    Serial.printf("Touch: threshold %d, monitor mode %s after %d s, rate %d active / %d monitor, chip 0x%02X, firmware %d\n",
                  readTouchReg(TOUCH_REG_THRESHOLD),
                  readTouchReg(TOUCH_REG_CTRL) ? "on" : "off",
                  readTouchReg(TOUCH_REG_MONITOR_AFTER),
                  readTouchReg(TOUCH_REG_RATE_ACTIVE),
                  readTouchReg(TOUCH_REG_RATE_MONITOR),
                  readTouchReg(TOUCH_REG_CHIP_ID),
                  readTouchReg(TOUCH_REG_FIRMWARE));
}

void ft6236_set_threshold(int threshold)
{
    writeTouchReg(TOUCH_REG_THRESHOLD, constrain(threshold, 1, 255));
}

int ft6236_last_points = -1;
int ft6236_last_event = -1;

int ft6236_pos(int pos[2])
{
    int XL = 0;
    int XH = 0;
    int YL = 0;
    int YH = 0;

    ft6236_last_points = readTouchReg(TOUCH_REG_POINTS) & 0x0F;
    XH = readTouchReg(TOUCH_REG_XH);
    ft6236_last_event = XH >> 6;
    if (XH >> 6 == 1)
    {
        pos[0] = -1;
        pos[1] = -1;
        return 0;
    }
    XL = readTouchReg(TOUCH_REG_XL);
    YH = readTouchReg(TOUCH_REG_YH);
    YL = readTouchReg(TOUCH_REG_YL);

    pos[0] = ((XH & 0x0F) << 8) | XL;
    pos[1] = ((YH & 0x0F) << 8) | YL;

    if (pos[0] == 4095)
    {
        pos[0] = -1;
        pos[1] = -1;
        return 0;
    }

    return 1;
}