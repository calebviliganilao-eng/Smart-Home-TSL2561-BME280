#pragma once
#include <math.h>
#include <stdint.h>

/* T/FN/CL datasheet formula, fixed 402 ms integration and 1x gain.
 * https://files.seeedstudio.com/wiki/Grove-Digital_Light_Sensor/res/TSL2561T.pdf
 * Fixed gain favors room/daylight measurements over sub-lux resolution.
 */
static inline float tsl2561_lux(uint16_t broadband, uint16_t infrared)
{
    if (broadband >= 65000 || infrared >= 65000) return NAN;
    if (broadband == 0) return infrared == 0 ? 0.0f : NAN;
    float ch0 = broadband * 16.0f;
    float ch1 = infrared * 16.0f;
    float ratio = ch1 / ch0;
    float lux = 0.0f;
    if (ratio <= 0.50f) {
        lux = 0.0304f * ch0 - 0.062f * ch0 * powf(ratio, 1.4f);
    } else if (ratio <= 0.61f) {
        lux = 0.0224f * ch0 - 0.031f * ch1;
    } else if (ratio <= 0.80f) {
        lux = 0.0128f * ch0 - 0.0153f * ch1;
    } else if (ratio <= 1.30f) {
        lux = 0.00146f * ch0 - 0.00112f * ch1;
    }
    return fmaxf(0.0f, lux);
}
