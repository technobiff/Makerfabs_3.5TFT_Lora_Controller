#ifndef _Touch_H_
#define _Touch_H_

#include <arduino.h>
#include "makerfabs_pin.h"

#ifdef FT6236_TOUCH
#include "FT6236.h"
#endif


void touch_init();
int get_touch(int pos[2]);
void pos_rotation(int pos[2], int rotation);
extern int touch_raw[2];   // Last position as the panel reported it, before rotation

// Touch calibration: screen x = x[0] + x[1]*panel_x + x[2]*panel_y, and the same for y.
// It's measured with "calib" on serial and kept in flash (NVS). Without one, the
// panel position is just rotated to the screen.
struct TouchCal
{
    float x[3];
    float y[3];
};
void touch_cal_map(const TouchCal &c, float px, float py, float &x, float &y);
bool touch_cal_fit(const float sx[], const float sy[], const float px[], const float py[], int n,
                   TouchCal &out, float &rms, float &worst);
void touch_cal_set(const TouchCal &c);   // Use it from now on and save it
void touch_cal_clear();                  // Back to the plain rotation
bool touch_cal_get(TouchCal &c);         // false when there's no calibration

#endif
