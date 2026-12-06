#include <arduino.h>
#include <Wire.h>
#include "makerfabs_pin.h"

#define TOUCH_I2C_ADD 0x38

#define TOUCH_REG_POINTS 0x02  // Number of fingers down (0-2)
#define TOUCH_REG_XL 0x04
#define TOUCH_REG_XH 0x03
#define TOUCH_REG_YL 0x06
#define TOUCH_REG_YH 0x05

// Controller settings (FocalTech FT6x36 registers)
#define TOUCH_REG_THRESHOLD     0x80  // How strong a touch must be to count; lower is more sensitive
#define TOUCH_REG_CTRL          0x86  // 1 = drop to monitor mode (slower scanning) when idle, 0 = stay active
#define TOUCH_REG_MONITOR_AFTER 0x87  // Seconds without a touch before monitor mode
#define TOUCH_REG_RATE_ACTIVE   0x88
#define TOUCH_REG_RATE_MONITOR  0x89
#define TOUCH_REG_CHIP_ID       0xA3
#define TOUCH_REG_FIRMWARE      0xA6

int readTouchReg(int reg);
void writeTouchReg(int reg, int value);
int getTouchPointX();
int getTouchPointY();

void ft6236_init();
int ft6236_pos(int pos[2]);
void ft6236_print_settings();
void ft6236_set_threshold(int threshold);
extern int ft6236_last_points;  // From the last ft6236_pos(): fingers down
extern int ft6236_last_event;   // and the event flag (0 down, 1 up, 2 contact, 3 none)
