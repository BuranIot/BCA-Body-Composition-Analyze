#include "app.h"

#include <math.h>
#include <string.h>

#include "main.h"
#include "meas.h"
#include "proto.h"

/* Settings kept in the last 2 KB flash page (G431KB: 128 KB, page 63) */
#define CFG_ADDR 0x0801F800u
#define CFG_PAGE 63u
#define CFG_MAGIC 0xB1A5u
#define BLOCKS_MAX 1024
#define SWEEP_MAX 8
#define CONTACT_BLOCKS 4
#define WAVE_MAX 120
#define SWEEP_WAVE 100 /* 24 + 5 + 200 bytes fits in one frame */

static uint16_t avg_blocks = 64;
static uint8_t state;      /* 0 idle, 1 measuring, 2 DAC test */
static uint8_t flags;      /* bit0 config loaded from flash, bit1 clip in last result */
static uint8_t last_err;
static bool stop_req;

static void put_u16(uint8_t *p, uint16_t v) { memcpy(p, &v, 2); }
static void put_u32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static void put_f32(uint8_t *p, float v) { memcpy(p, &v, 4); }
static uint16_t get_u16(const uint8_t *p) { uint16_t v; memcpy(&v, p, 2); return v; }
static uint32_t get_u32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }

static void fail(uint8_t cmd, uint8_t code)
{
  last_err = code;
  proto_error(cmd, code);
}

/* ---- Flash config: one 64-bit word = magic | amplitude | blocks | ~magic ---- */
static void cfg_load(void)
{
  const volatile uint16_t *w = (const volatile uint16_t *)CFG_ADDR;
  if (w[0] != CFG_MAGIC || w[3] != (uint16_t)~CFG_MAGIC)
    return;
  if (w[2] >= 1 && w[2] <= BLOCKS_MAX)
    avg_blocks = w[2];
  meas_set_amplitude(w[1]);
  flags |= 1;
}

static bool flash_wait(void)
{
  while (FLASH->SR & FLASH_SR_BSY);
  return !(FLASH->SR & (FLASH_SR_PROGERR | FLASH_SR_WRPERR | FLASH_SR_PGAERR |
                        FLASH_SR_SIZERR | FLASH_SR_PGSERR));
}

static bool cfg_save(void)
{
  uint32_t lo = CFG_MAGIC | (uint32_t)meas_get_amplitude() << 16;
  uint32_t hi = avg_blocks | (uint32_t)(uint16_t)~CFG_MAGIC << 16;
  FLASH->KEYR = 0x45670123u;
  FLASH->KEYR = 0xCDEF89ABu;
  FLASH->SR = FLASH->SR; /* clear old error flags (write 1 to clear) */
  bool ok = flash_wait();
  FLASH->CR = FLASH_CR_PER | (CFG_PAGE << FLASH_CR_PNB_Pos);
  FLASH->CR |= FLASH_CR_STRT;
  ok = ok && flash_wait();
  FLASH->CR = FLASH_CR_PG;
  if (ok) {
    *(volatile uint32_t *)CFG_ADDR = lo;
    __ISB();
    *(volatile uint32_t *)(CFG_ADDR + 4) = hi;
    ok = flash_wait();
  }
  FLASH->CR = FLASH_CR_LOCK;
  return ok;
}

/* ---- While measuring: STOP aborts, anything else gets BUSY ---- */
static bool poll_abort(void)
{
  proto_frame_t f;
  while (proto_get(&f)) {
    if (f.crc_ok && f.cmd == CMD_STOP)
      stop_req = true;
    else
      fail(f.cmd, f.crc_ok ? ERR_BUSY : ERR_CRC);
  }
  return stop_req;
}

static void finish_abort(uint8_t cmd)
{
  fail(cmd, ERR_ABORTED);
  proto_send(REPLY(CMD_STOP), NULL, 0);
  stop_req = false;
}

/* Fill freq + V1 + V2 + clip (22 bytes) */
static uint8_t pack_result(uint8_t *p, const meas_result_t *r)
{
  put_u32(p, r->freq_hz);
  put_f32(p + 4, r->v1_re);
  put_f32(p + 8, r->v1_im);
  put_f32(p + 12, r->v2_re);
  put_f32(p + 16, r->v2_im);
  put_u16(p + 20, r->clip);
  return 22;
}

static int measure_at(uint32_t hz, uint16_t blocks, meas_result_t *r)
{
  int e = meas_set_freq(hz);
  if (e)
    return e;
  state = 1;
  e = meas_run(blocks, r, poll_abort);
  state = 0;
  if (!e) {
    flags = (uint8_t)((flags & ~2u) | (r->clip ? 2u : 0u));
  }
  return e;
}

static void handle(const proto_frame_t *f)
{
  const uint8_t *d = f->data;
  uint8_t out[255];
  meas_result_t r;
  int e;
  if (!f->crc_ok) {
    fail(f->cmd, ERR_CRC);
    return;
  }
#define NEED(n) do { if (f->len != (n)) { fail(f->cmd, ERR_LEN); return; } } while (0)

  switch (f->cmd) {
  case CMD_PING:
    proto_send(REPLY(CMD_PING), NULL, 0);
    break;
  case CMD_GET_INFO:
    out[0] = FW_MAJOR; out[1] = FW_MINOR; out[2] = FW_PATCH; out[3] = MEAS_HW_REV;
    memcpy(out + 4, (const void *)UID_BASE, 12);
    put_f32(out + 16, MEAS_RREF_OHM);
    put_f32(out + 20, MEAS_GAIN_V1);
    put_f32(out + 24, MEAS_GAIN_V2);
    proto_send(REPLY(CMD_GET_INFO), out, 28);
    break;
  case CMD_GET_STATUS:
    out[0] = state; out[1] = flags; out[2] = last_err;
    proto_send(REPLY(CMD_GET_STATUS), out, 3);
    break;
  case CMD_RESET:
    proto_send(REPLY(CMD_RESET), NULL, 0);
    while (!LL_USART_IsActiveFlag_TC(USART1));
    NVIC_SystemReset();
    break;
  case CMD_SELF_TEST: {
    uint32_t f0 = meas_get_freq();
    e = measure_at(50000, CONTACT_BLOCKS, &r);
    if (e) { fail(f->cmd, (uint8_t)e); break; }
    uint16_t dc1 = meas_dc_mv(0), dc2 = meas_dc_mv(1);
    float a2 = r.v2_re * r.v2_re + r.v2_im * r.v2_im;
    out[0] = (uint8_t)(((dc2 > 1485 && dc2 < 1815) ? 1 : 0) |  /* VMID ~1.65 V */
                       (a2 > 0.05f * 0.05f ? 2 : 0) |          /* DAC reaches ADC2 */
                       ((dc1 > 100 && dc1 < 3200) ? 4 : 0) |   /* ADC1 not stuck */
                       ((dc2 > 100 && dc2 < 3200) ? 8 : 0));
    put_u16(out + 1, dc2);
    meas_set_freq(f0);
    proto_send(REPLY(CMD_SELF_TEST), out, 3);
    break;
  }
  case CMD_ECHO:
    proto_send(REPLY(CMD_ECHO), d, f->len);
    break;

  case CMD_SET_AMPLITUDE:
    NEED(2);
    put_u16(out, meas_set_amplitude(get_u16(d)));
    proto_send(REPLY(CMD_SET_AMPLITUDE), out, 2);
    break;
  case CMD_GET_AMPLITUDE:
    put_u16(out, meas_get_amplitude());
    proto_send(REPLY(CMD_GET_AMPLITUDE), out, 2);
    break;
  case CMD_SET_AVERAGING: {
    NEED(2);
    uint16_t b = get_u16(d);
    if (b < 1 || b > BLOCKS_MAX) { fail(f->cmd, ERR_RANGE); break; }
    avg_blocks = b;
    put_u16(out, b);
    proto_send(REPLY(CMD_SET_AVERAGING), out, 2);
    break;
  }
  case CMD_GET_AVERAGING:
    put_u16(out, avg_blocks);
    proto_send(REPLY(CMD_GET_AVERAGING), out, 2);
    break;
  case CMD_SAVE_CONFIG:
    if (cfg_save())
      proto_send(REPLY(CMD_SAVE_CONFIG), NULL, 0);
    else
      fail(f->cmd, ERR_HW);
    break;

  case CMD_MEASURE: {
    NEED(6);
    uint16_t b = get_u16(d + 4);
    if (b > BLOCKS_MAX) { fail(f->cmd, ERR_RANGE); break; }
    e = measure_at(get_u32(d), b ? b : avg_blocks, &r);
    if (e == ERR_ABORTED) finish_abort(f->cmd);
    else if (e) fail(f->cmd, (uint8_t)e);
    else proto_send(REPLY(CMD_MEASURE), out, pack_result(out, &r));
    break;
  }
  case CMD_SWEEP: {
    uint8_t n = f->len ? d[0] : 0;
    if (n < 1 || n > SWEEP_MAX || f->len != 1 + 4 * n + 2) { fail(f->cmd, ERR_LEN); break; }
    uint16_t b = get_u16(d + 1 + 4 * n);
    if (b > BLOCKS_MAX) { fail(f->cmd, ERR_RANGE); break; }
    for (uint8_t i = 0; i < n; i++) {
      e = measure_at(get_u32(d + 1 + 4 * i), b ? b : avg_blocks, &r);
      if (e == ERR_ABORTED) { finish_abort(f->cmd); break; }
      if (e) { fail(f->cmd, (uint8_t)e); break; }
      /* index, count, result, then a V1 waveform for the Pi's live view */
      out[0] = i;
      out[1] = n;
      uint8_t len = (uint8_t)(2 + pack_result(out + 2, &r));
      int16_t w[SWEEP_WAVE];
      uint32_t period;
      uint8_t nw = meas_wave(0, SWEEP_WAVE, w, &period);
      out[len] = nw;
      put_u32(out + len + 1, period);
      memcpy(out + len + 5, w, 2u * nw);
      proto_send(REPLY(CMD_SWEEP), out, (uint8_t)(len + 5 + 2 * nw));
    }
    break;
  }
  case CMD_CONTACT: {
    NEED(4);
    e = measure_at(get_u32(d), CONTACT_BLOCKS, &r);
    if (e == ERR_ABORTED) { finish_abort(f->cmd); break; }
    if (e) { fail(f->cmd, (uint8_t)e); break; }
    put_u32(out, r.freq_hz);
    put_f32(out + 4, sqrtf(r.v1_re * r.v1_re + r.v1_im * r.v1_im));
    put_f32(out + 8, sqrtf(r.v2_re * r.v2_re + r.v2_im * r.v2_im));
    put_u16(out + 12, r.clip);
    proto_send(REPLY(CMD_CONTACT), out, 14);
    break;
  }
  case CMD_STOP: /* nothing running */
    proto_send(REPLY(CMD_STOP), NULL, 0);
    break;
  case CMD_GET_WAVE: {
    NEED(2);
    uint8_t ch = d[0], n = d[1] > WAVE_MAX ? WAVE_MAX : d[1];
    if (ch > 1) { fail(f->cmd, ERR_RANGE); break; }
    int16_t w[WAVE_MAX];
    uint32_t period;
    n = meas_wave(ch, n, w, &period);
    out[0] = ch;
    out[1] = n;
    put_u32(out + 2, period);
    memcpy(out + 6, w, 2u * n);
    proto_send(REPLY(CMD_GET_WAVE), out, (uint8_t)(6 + 2 * n));
    break;
  }

  case CMD_DAC_ON:
    NEED(4);
    e = meas_set_freq(get_u32(d));
    if (e) { fail(f->cmd, (uint8_t)e); break; }
    state = 2;
    proto_send(REPLY(CMD_DAC_ON), NULL, 0);
    break;
  case CMD_DAC_OFF:
    meas_dac_enable(false);
    state = 0;
    proto_send(REPLY(CMD_DAC_OFF), NULL, 0);
    break;
  case CMD_READ_ADC:
    NEED(1);
    if (d[0] > 1) { fail(f->cmd, ERR_RANGE); break; } /* VMID/VREFINT are not wired to an ADC */
    put_u16(out, meas_dc_mv(d[0]));
    put_u16(out + 2, (uint16_t)(meas_dc_mv(d[0]) / (3300.0f / 4095.0f) + 0.5f));
    proto_send(REPLY(CMD_READ_ADC), out, 4);
    break;
  default:
    fail(f->cmd, ERR_UNKNOWN);
  }
#undef NEED
}

void app_init(void)
{
  meas_init();
  cfg_load();
  LL_USART_EnableIT_RXNE_RXFNE(USART1);
  uint8_t evt = EVT_BOOT;
  proto_send(CMD_EVENT, &evt, 1);
}

void app_loop(void)
{
  proto_frame_t f;
  if (proto_get(&f))
    handle(&f);
}

void app_uart_irq(void)
{
  if (LL_USART_IsActiveFlag_ORE(USART1))
    LL_USART_ClearFlag_ORE(USART1);
  if (LL_USART_IsActiveFlag_FE(USART1))
    LL_USART_ClearFlag_FE(USART1);
  if (LL_USART_IsActiveFlag_NE(USART1))
    LL_USART_ClearFlag_NE(USART1);
  while (LL_USART_IsActiveFlag_RXNE_RXFNE(USART1))
    proto_rx_byte(LL_USART_ReceiveData8(USART1));
}
