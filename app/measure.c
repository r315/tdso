#include "measure.h"

/*
 * The scope maps the full 12-bit ADC range (4096 counts) over 8 vertical
 * divisions, i.e. 512 counts per division.
 */
#define COUNTS_PER_DIVISION 512U

static uint32_t isqrt64(uint64_t n)
{
    uint64_t x;
    uint64_t y;

    if(n == 0)
        return 0;

    x = n;
    y = (x + 1) / 2;
    while(y < x){
        x = y;
        y = (x + n / x) / 2;
    }
    return (uint32_t)x;
}

void MEAS_Compute(const int16_t *samples, uint16_t count,
                  uint32_t sample_interval_us, uint32_t vscale_mv_per_div,
                  MeasureResult *result)
{
    int32_t vmin = 32767;
    int32_t vmax = -32768;
    uint64_t sum = 0;
    uint64_t sumsq = 0;
    uint32_t i;

    if(result == 0)
        return;

    result->valid = 0;
    result->min_raw = 0;
    result->max_raw = 0;
    result->vpp_mv = 0;
    result->vavg_mv = 0;
    result->vrms_mv = 0;
    result->freq_hz = 0;

    if(samples == 0 || count < 2 || sample_interval_us == 0 || vscale_mv_per_div == 0)
        return;

    for(i = 0; i < count; i++){
        int32_t s = samples[i];
        if(s < vmin) vmin = s;
        if(s > vmax) vmax = s;
        sum += (uint64_t)s;
        sumsq += (uint64_t)((int64_t)s * s);
    }

    result->valid = 1;
    result->min_raw = (int16_t)vmin;
    result->max_raw = (int16_t)vmax;

    result->vpp_mv = (uint32_t)((((uint64_t)(vmax - vmin) * vscale_mv_per_div) +
                                 (COUNTS_PER_DIVISION / 2)) / COUNTS_PER_DIVISION);

    result->vavg_mv = (uint32_t)((sum * vscale_mv_per_div) /
                                  ((uint64_t)count * COUNTS_PER_DIVISION));

    result->vrms_mv = isqrt64((sumsq * vscale_mv_per_div * vscale_mv_per_div) /
                              ((uint64_t)count * COUNTS_PER_DIVISION * COUNTS_PER_DIVISION));

    /*
     * Frequency estimation using rising crossings of the midpoint with
     * hysteresis to reject noise. Requires at least 2 crossings and a
     * meaningful amplitude.
     */
    if((vmax - vmin) >= 32){
        int32_t mid = (vmin + vmax) / 2;
        int32_t hyst = (vmax - vmin) / 8;
        uint32_t edges = 0;
        uint32_t first = 0;
        uint32_t last = 0;
        uint8_t high = 0;

        if(hyst < 2)
            hyst = 2;

        for(i = 0; i < count; i++){
            int32_t s = samples[i];
            if(!high){
                if(s >= mid + hyst){
                    high = 1;
                    if(edges == 0)
                        first = i;
                    last = i;
                    edges++;
                }
            }else if(s <= mid - hyst){
                high = 0;
            }
        }

        if(edges >= 2){
            uint32_t periods = edges - 1;
            uint64_t span_us = (uint64_t)(last - first) * sample_interval_us;
            if(span_us > 0){
                result->freq_hz = (uint32_t)(((uint64_t)periods * 1000000ULL +
                                              (span_us / 2)) / span_us);
            }
        }
    }
}
