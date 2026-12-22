#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "measure.h"

static void test_flat(void)
{
    int16_t samples[64];
    MeasureResult r;

    memset(samples, 0, sizeof(samples));
    for(int i = 0; i < 64; i++)
        samples[i] = 2048;

    MEAS_Compute(samples, 64, 10, 1000, &r);
    assert(r.valid == 1);
    assert(r.min_raw == 2048 && r.max_raw == 2048);
    assert(r.vpp_mv == 0);
    assert(r.vavg_mv == 4000); /* 2048 / 512 = 4 divisions * 1 V/div */
    assert(r.vrms_mv == 4000);
    assert(r.freq_hz == 0);
}

static void test_sine(void)
{
    int16_t samples[256];
    MeasureResult r;

    /*
     * 8 full cycles over 256 samples (32 samples per cycle), sample interval
     * 125 us -> 250 Hz.
     */
    static const int16_t lut[16] = {
        0, 383, 707, 924, 1000, 924, 707, 383,
        0, -383, -707, -924, -1000, -924, -707, -383
    };
    for(int i = 0; i < 256; i++)
        samples[i] = (int16_t)(2048 + lut[(i / 2) % 16]);

    MEAS_Compute(samples, 256, 125, 1000, &r);
    assert(r.valid == 1);
    assert(r.max_raw == 2048 + 1000);
    assert(r.min_raw == 2048 - 1000);
    assert(r.vpp_mv >= 3900 && r.vpp_mv <= 3910);
    assert(r.vavg_mv >= 3999 && r.vavg_mv <= 4001);
    assert(r.vrms_mv > 4200 && r.vrms_mv < 4270); /* ~2 Vrms sine riding on 4 V */
    assert(r.freq_hz >= 245 && r.freq_hz <= 255);
}

static void test_invalid(void)
{
    MeasureResult r;
    int16_t sample = 0;

    MEAS_Compute(0, 0, 10, 1000, &r);
    assert(r.valid == 0);
    MEAS_Compute(&sample, 1, 10, 1000, &r);
    assert(r.valid == 0);
    MEAS_Compute(&sample, 1, 0, 1000, &r);
    assert(r.valid == 0);
    MEAS_Compute(&sample, 1, 10, 0, &r);
    assert(r.valid == 0);
}

int main(void)
{
    test_flat();
    test_sine();
    test_invalid();
    printf("measure tests passed\n");
    return 0;
}
