#ifndef _measure_h_
#define _measure_h_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t valid;          /* 1 if the buffer contained usable samples */
    int16_t min_raw;        /* minimum raw ADC sample */
    int16_t max_raw;        /* maximum raw ADC sample */
    uint32_t vpp_mv;        /* peak-to-peak voltage in mV */
    uint32_t vavg_mv;       /* average voltage in mV */
    uint32_t vrms_mv;       /* RMS voltage in mV */
    uint32_t freq_hz;       /* estimated frequency in Hz, 0 if unknown */
} MeasureResult;

/*
 * Compute basic measurements from a buffer of raw ADC samples.
 *
 * samples              : raw ADC samples (0..4095)
 * count                : number of samples
 * sample_interval_us   : time between adjacent samples in microseconds
 * vscale_mv_per_div    : vertical scale in mV per grid division
 */
void MEAS_Compute(const int16_t *samples, uint16_t count,
                  uint32_t sample_interval_us, uint32_t vscale_mv_per_div,
                  MeasureResult *result);

#ifdef __cplusplus
}
#endif

#endif /* _measure_h_ */
