#include "touch.h"
#include <Preferences.h>

static TouchCal cal;
static bool cal_ok = false;

void touch_init()
{
#ifdef FT6236_TOUCH
    ft6236_init();
#endif
    Preferences prefs;
    if (prefs.begin("touch", true))
    {
        cal_ok = prefs.getBytes("cal", &cal, sizeof(cal)) == sizeof(cal);
        prefs.end();
    }
    Serial.println(cal_ok ? "Touch calibration loaded" : "Touch: no calibration, using the plain rotation");
}

int touch_raw[2] = {-1, -1};

int get_touch(int pos[2])
{
    int temp = 0;
#ifdef FT6236_TOUCH
    temp = ft6236_pos(pos);
#endif
    touch_raw[0] = pos[0];
    touch_raw[1] = pos[1];
    if (cal_ok && pos[0] >= 0)
    {
        const int w = (SCREEN_ROTATION & 1) ? LCD_HEIGHT : LCD_WIDTH;
        const int h = (SCREEN_ROTATION & 1) ? LCD_WIDTH : LCD_HEIGHT;
        float x, y;
        touch_cal_map(cal, pos[0], pos[1], x, y);
        pos[0] = constrain((int)lroundf(x), 0, w - 1);
        pos[1] = constrain((int)lroundf(y), 0, h - 1);
    }
    else
        pos_rotation(pos, SCREEN_ROTATION);
    return temp;
}

void touch_cal_map(const TouchCal &c, float px, float py, float &x, float &y)
{
    x = c.x[0] + c.x[1] * px + c.x[2] * py;
    y = c.y[0] + c.y[1] * px + c.y[2] * py;
}

// Least-squares fit of the screen position (sx, sy) from the panel position (px, py)
// over n taps. Reports the error left at the taps; false if they all lie in a line.
bool touch_cal_fit(const float sx[], const float sy[], const float px[], const float py[], int n,
                   TouchCal &out, float &rms, float &worst)
{
    if (n < 3)
        return false;
    //Work around the mean panel position, which keeps the sums well conditioned and
    //separates the constant term from the two slopes
    double mx = 0, my = 0;
    for (int i = 0; i < n; i++)
    {
        mx += px[i];
        my += py[i];
    }
    mx /= n;
    my /= n;
    double suu = 0, suv = 0, svv = 0, bx[3] = {0, 0, 0}, by[3] = {0, 0, 0};
    for (int i = 0; i < n; i++)
    {
        double u = px[i] - mx, v = py[i] - my;
        suu += u * u;
        suv += u * v;
        svv += v * v;
        bx[0] += sx[i];
        bx[1] += u * sx[i];
        bx[2] += v * sx[i];
        by[0] += sy[i];
        by[1] += u * sy[i];
        by[2] += v * sy[i];
    }
    double det = suu * svv - suv * suv;
    if (det <= 1e-6 * (suu * svv + 1))
        return false;

    auto solve = [&](const double b[3], float a[3]) {
        double s1 = (svv * b[1] - suv * b[2]) / det;
        double s2 = (suu * b[2] - suv * b[1]) / det;
        a[0] = b[0] / n - s1 * mx - s2 * my;
        a[1] = s1;
        a[2] = s2;
    };
    solve(bx, out.x);
    solve(by, out.y);

    double sum = 0;
    worst = 0;
    for (int i = 0; i < n; i++)
    {
        float x, y;
        touch_cal_map(out, px[i], py[i], x, y);
        float e = hypotf(x - sx[i], y - sy[i]);
        sum += e * e;
        if (e > worst)
            worst = e;
    }
    rms = sqrt(sum / n);
    return true;
}

void touch_cal_set(const TouchCal &c)
{
    cal = c;
    cal_ok = true;
    Preferences prefs;
    if (prefs.begin("touch", false))
    {
        prefs.putBytes("cal", &cal, sizeof(cal));
        prefs.end();
    }
}

void touch_cal_clear()
{
    cal_ok = false;
    Preferences prefs;
    if (prefs.begin("touch", false))
    {
        prefs.remove("cal");
        prefs.end();
    }
}

bool touch_cal_get(TouchCal &c)
{
    c = cal;
    return cal_ok;
}

//transform touch screen pos
void pos_rotation(int pos[2], int rotation)
{
    if (pos[0] == -1)
        return;
    if (rotation == 0)
    {
        return;
    }
    //The touch panel reports portrait coordinates (x 0-319, y 0-479)
    if (rotation == 1)
    {
        //Landscape: rotation 3 turned 180 degrees
        int tempx = pos[1];
        int tempy = LCD_WIDTH - pos[0];
        pos[0] = tempx;
        pos[1] = tempy;
    }
    if (rotation == 3)
    {
        int tempx = LCD_HEIGHT - pos[1];
        int tempy = pos[0];
        pos[0] = tempx;
        pos[1] = tempy;
    }
}
