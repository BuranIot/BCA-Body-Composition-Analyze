/* Sine excitation (DAC, PA4) and simultaneous capture of V1 = body (ADC1, PA0)
 * and V2 = Rref current (ADC2, PA1), both clocked by TIM6 at FS_HZ, with a
 * single-bin DFT at the excitation frequency. */
#ifndef MEAS_H
#define MEAS_H

#include <stdbool.h>
#include <stdint.h>

#define MEAS_FS_HZ (170000000.0f / 106) /* TIM6 TRGO, 1.6038 MHz */
#define MEAS_N_MIN 8                    /* DAC points per period -> max ~200 kHz */
#define MEAS_N_MAX 400                  /* -> min ~4 kHz */
#define MEAS_HW_REV 1
#define MEAS_RREF_OHM 1000.0f
#define MEAS_GAIN_V1 2.984f /* AD8226 */
#define MEAS_GAIN_V2 3.004f /* MCP6022 */

typedef struct {
  uint32_t freq_hz;                 /* actual frequency: FS / points per period */
  float v1_re, v1_im, v2_re, v2_im; /* volts at the ADC pins, V2 phase rotated to 0 */
  uint16_t clip;                    /* samples at or near the ADC rails */
} meas_result_t;

void meas_init(void);
/* Returns 0 or an ERR_ code. Restarts the sine at the nearest exact frequency. */
int meas_set_freq(uint32_t hz);
uint32_t meas_get_freq(void);
void meas_dac_enable(bool on);
/* mV peak-to-peak, 50..3000. Returns the value applied. */
uint16_t meas_set_amplitude(uint16_t mvpp);
uint16_t meas_get_amplitude(void);
/* Average `blocks` captures; abort() is polled after each one (may be NULL).
 * Returns 0, ERR_ABORTED or ERR_HW. */
int meas_run(uint16_t blocks, meas_result_t *r, bool (*abort)(void));
/* Up to n samples of the last capture (ch 0 = V1, 1 = V2), minus midscale. */
uint8_t meas_wave(uint8_t ch, uint8_t n, int16_t *out, uint32_t *period_ns);
/* Mean of the last capture in mV (DC level) */
uint16_t meas_dc_mv(uint8_t ch);

#endif
