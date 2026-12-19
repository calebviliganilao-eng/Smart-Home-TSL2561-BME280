#include <assert.h>
#include <stdio.h>
#include "../src/tsl2561_lux.h"

int main(void)
{
    assert(tsl2561_lux(0, 0) == 0.0f);
    assert(isnan(tsl2561_lux(0, 1)));
    assert(isnan(tsl2561_lux(65000, 100)));
    assert(isnan(tsl2561_lux(100, 65535)));
    assert(fabsf(tsl2561_lux(1000, 0) - 486.4f) < 0.01f);
    assert(fabsf(tsl2561_lux(1000, 550) - 85.6f) < 0.01f);
    assert(fabsf(tsl2561_lux(1000, 700) - 33.44f) < 0.01f);
    assert(fabsf(tsl2561_lux(1000, 1000) - 5.44f) < 0.01f);
    assert(tsl2561_lux(1000, 1400) == 0.0f);
    assert(tsl2561_lux(2000, 400) > tsl2561_lux(1000, 200));
    for (int ir = 0; ir <= 2000; ir++) {
        float lux = tsl2561_lux(1000, ir);
        assert(isfinite(lux) && lux >= 0.0f);
    }
    puts("TSL2561 lux checks passed");
    return 0;
}
