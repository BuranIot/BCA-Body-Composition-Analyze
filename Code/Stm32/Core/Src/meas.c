#include "meas.h"

#include <math.h>

#include "main.h"
#include "proto.h"

#define CAP_MAX 2048     /* words: low half ADC1 (V1), high half ADC2 (V2) */
#define CAP_TIMEOUT 2000000 /* loop count, ~ tens of ms; a capture takes 1.3 ms */
#define CLIP_LO 8
#define CLIP_HI 4087
#define MV_PER_CODE (3300.0f / 4095.0f)

static uint16_t dac_tab[MEAS_N_MAX];
static float cos_t[MEAS_N_MAX], sin_t[MEAS_N_MAX];
static uint32_t cap[CAP_MAX];
static uint16_t n_pts = 32, cap_len = CAP_MAX;
static uint16_t amp_mvpp = 1612; /* +-1000 codes, as in the bring-up */
static bool have_cap;

static void adc_enable(ADC_TypeDef *adc)
{
  LL_ADC_StartCalibration(adc, LL_ADC_SINGLE_ENDED);
  while (LL_ADC_IsCalibrationOnGoing(adc));
  LL_mDelay(1); /* RM: wait >= 4 ADC clocks after calibration before ADEN */
  LL_ADC_ClearFlag_ADRDY(adc);
  LL_ADC_Enable(adc);
  while (!LL_ADC_IsActiveFlag_ADRDY(adc));
}

static void load_tables(void)
{
  float amp = amp_mvpp / 2.0f / MV_PER_CODE;
  for (int i = 0; i < n_pts; i++) {
    float a = 2.0f * (float)M_PI * i / n_pts;
    sin_t[i] = sinf(a);
    cos_t[i] = cosf(a);
    dac_tab[i] = (uint16_t)lroundf(2048.0f + amp * sin_t[i]);
  }
}

/* Reload the DAC DMA with the current table; TIM6 is stopped meanwhile */
static void restart_sine(void)
{
  LL_TIM_DisableCounter(TIM6);
  LL_DMA_DisableChannel(DMA1, LL_DMA_CHANNEL_2);
  while (LL_DMA_IsEnabledChannel(DMA1, LL_DMA_CHANNEL_2));
  load_tables();
  LL_DMA_SetDataLength(DMA1, LL_DMA_CHANNEL_2, n_pts);
  LL_DMA_EnableChannel(DMA1, LL_DMA_CHANNEL_2);
  cap_len = (CAP_MAX / n_pts) * n_pts; /* whole periods only: the DFT bin is exact */
  have_cap = false;
  LL_TIM_SetCounter(TIM6, 0);
  LL_TIM_EnableCounter(TIM6);
}

void meas_init(void)
{
  /* DAC: circular DMA streams dac_tab[] on every TIM6 TRGO */
  LL_DAC_SetHighFrequencyMode(DAC1, LL_DAC_HIGH_FREQ_MODE_ABOVE_160MHZ); /* HCLK = 170 MHz; CubeMX leaves it off */
  LL_DMA_ConfigAddresses(DMA1, LL_DMA_CHANNEL_2, (uint32_t)dac_tab,
      LL_DAC_DMA_GetRegAddr(DAC1, LL_DAC_CHANNEL_1, LL_DAC_DMA_REG_DATA_12BITS_RIGHT_ALIGNED),
      LL_DMA_DIRECTION_MEMORY_TO_PERIPH);
  LL_DAC_EnableDMAReq(DAC1, LL_DAC_CHANNEL_1);
  LL_DAC_Enable(DAC1, LL_DAC_CHANNEL_1);
  while (!LL_DAC_IsReady(DAC1, LL_DAC_CHANNEL_1));

  /* ADC1+ADC2 dual simultaneous, packed 2x16 bit words, one-shot DMA per capture */
  LL_DMA_SetMode(DMA1, LL_DMA_CHANNEL_1, LL_DMA_MODE_NORMAL);
  LL_DMA_ConfigAddresses(DMA1, LL_DMA_CHANNEL_1,
      LL_ADC_DMA_GetRegAddr(ADC1, LL_ADC_DMA_REG_REGULAR_DATA_MULTI), (uint32_t)cap,
      LL_DMA_DIRECTION_PERIPH_TO_MEMORY);
  adc_enable(ADC1);
  adc_enable(ADC2);
  meas_set_freq(50000);
}

int meas_set_freq(uint32_t hz)
{
  if (hz < MEAS_FS_HZ / MEAS_N_MAX || hz > MEAS_FS_HZ / MEAS_N_MIN)
    return ERR_RANGE;
  n_pts = (uint16_t)lroundf(MEAS_FS_HZ / hz);
  if (n_pts < MEAS_N_MIN) n_pts = MEAS_N_MIN;
  if (n_pts > MEAS_N_MAX) n_pts = MEAS_N_MAX;
  restart_sine();
  return 0;
}

uint32_t meas_get_freq(void) { return (uint32_t)lroundf(MEAS_FS_HZ / n_pts); }

void meas_dac_enable(bool on)
{
  if (on)
    LL_TIM_EnableCounter(TIM6);
  else
    LL_TIM_DisableCounter(TIM6); /* output holds its last code */
}

uint16_t meas_set_amplitude(uint16_t mvpp)
{
  amp_mvpp = mvpp < 50 ? 50 : mvpp > 3000 ? 3000 : mvpp;
  restart_sine();
  return amp_mvpp;
}

uint16_t meas_get_amplitude(void) { return amp_mvpp; }

/* One capture of cap_len samples per channel */
static bool capture(void)
{
  if (LL_ADC_REG_IsConversionOngoing(ADC1)) {
    LL_ADC_REG_StopConversion(ADC1);
    while (LL_ADC_REG_IsStopConversionOngoing(ADC1));
  }
  LL_DMA_DisableChannel(DMA1, LL_DMA_CHANNEL_1);
  LL_DMA_ClearFlag_GI1(DMA1);
  LL_DMA_SetDataLength(DMA1, LL_DMA_CHANNEL_1, cap_len);
  LL_DMA_EnableChannel(DMA1, LL_DMA_CHANNEL_1);
  LL_ADC_ClearFlag_OVR(ADC1);
  LL_ADC_ClearFlag_OVR(ADC2);
  LL_ADC_REG_StartConversion(ADC1); /* master arms both; slave follows TIM6 via master */
  for (uint32_t t = 0; !LL_DMA_IsActiveFlag_TC1(DMA1); t++)
    if (t > CAP_TIMEOUT)
      return false;
  have_cap = true;
  return true;
}

int meas_run(uint16_t blocks, meas_result_t *r, bool (*abort)(void))
{
  if (!capture()) /* first one after a frequency change is settling, discard */
    return ERR_HW;
  float a1r = 0, a1i = 0, a2r = 0, a2i = 0;
  uint32_t clip = 0;
  for (uint16_t b = 0; b < blocks; b++) {
    if (!capture())
      return ERR_HW;
    float s1r = 0, s1i = 0, s2r = 0, s2i = 0;
    for (uint16_t i = 0, k = 0; i < cap_len; i++) {
      uint16_t x1 = cap[i] & 0xFFFF, x2 = cap[i] >> 16;
      clip += (x1 < CLIP_LO || x1 > CLIP_HI) + (x2 < CLIP_LO || x2 > CLIP_HI);
      float y1 = (float)x1 - 2048.0f, y2 = (float)x2 - 2048.0f; /* less float rounding */
      s1r += y1 * cos_t[k];
      s1i -= y1 * sin_t[k];
      s2r += y2 * cos_t[k];
      s2i -= y2 * sin_t[k];
      if (++k == n_pts)
        k = 0;
    }
    /* Each capture starts at a random point of the sine: rotate both so V2 has
     * phase 0, then average. Only V1/V2 matters to the Pi. */
    float m2 = sqrtf(s2r * s2r + s2i * s2i);
    if (m2 > 1e-3f) {
      float c = s2r / m2, s = -s2i / m2;
      float t = s1r * c - s1i * s;
      s1i = s1r * s + s1i * c;
      s1r = t;
      s2r = m2;
      s2i = 0;
    }
    a1r += s1r; a1i += s1i; a2r += s2r; a2i += s2i;
    if (abort && abort())
      return ERR_ABORTED;
  }
  float k = 2.0f / cap_len / blocks * MV_PER_CODE / 1000.0f; /* -> volts amplitude */
  r->freq_hz = meas_get_freq();
  r->v1_re = a1r * k; r->v1_im = a1i * k;
  r->v2_re = a2r * k; r->v2_im = a2i * k;
  r->clip = clip > 0xFFFF ? 0xFFFF : (uint16_t)clip;
  return 0;
}

uint8_t meas_wave(uint8_t ch, uint8_t n, int16_t *out, uint32_t *period_ns)
{
  if (!have_cap && !capture())
    return 0;
  uint16_t step = (uint16_t)(5u * n_pts / (n ? n : 1)); /* about 5 periods */
  if (step < 1) step = 1;
  while (step > 1 && (uint32_t)n * step > cap_len) step--;
  if ((uint32_t)n * step > cap_len) n = (uint8_t)(cap_len / step);
  for (uint8_t i = 0; i < n; i++) {
    uint32_t w = cap[i * step];
    out[i] = (int16_t)((ch ? w >> 16 : w & 0xFFFF) - 2048);
  }
  *period_ns = (uint32_t)lroundf(step * 1e9f / MEAS_FS_HZ);
  return n;
}

uint16_t meas_dc_mv(uint8_t ch)
{
  if (!have_cap && !capture())
    return 0;
  uint32_t sum = 0;
  for (uint16_t i = 0; i < cap_len; i++)
    sum += ch ? cap[i] >> 16 : cap[i] & 0xFFFF;
  return (uint16_t)lroundf(sum / (float)cap_len * MV_PER_CODE);
}
