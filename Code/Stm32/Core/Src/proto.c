#include "proto.h"

#include <string.h>

#include "main.h"

#define QLEN 4

static proto_frame_t q[QLEN];
static volatile uint8_t q_head, q_tail; /* head written by ISR, tail by main */

static enum { S_SOF, S_CMD, S_LEN, S_DATA, S_CRC } st;
static proto_frame_t rx;
static uint8_t rx_n, rx_crc;

uint8_t proto_crc8(uint8_t crc, const uint8_t *p, size_t n)
{
  while (n--) {
    crc ^= *p++;
    for (int i = 0; i < 8; i++)
      crc = crc & 0x80 ? (uint8_t)((crc << 1) ^ 0x07) : (uint8_t)(crc << 1);
  }
  return crc;
}

void proto_rx_byte(uint8_t b)
{
  switch (st) {
  case S_SOF:
    if (b == PROTO_SOF)
      st = S_CMD;
    break;
  case S_CMD:
    rx.cmd = b;
    rx_crc = proto_crc8(0, &b, 1);
    st = S_LEN;
    break;
  case S_LEN:
    rx.len = b;
    rx_n = 0;
    rx_crc = proto_crc8(rx_crc, &b, 1);
    st = b ? S_DATA : S_CRC;
    break;
  case S_DATA:
    rx.data[rx_n++] = b;
    rx_crc = proto_crc8(rx_crc, &b, 1);
    if (rx_n == rx.len)
      st = S_CRC;
    break;
  case S_CRC: {
    rx.crc_ok = b == rx_crc;
    uint8_t next = (q_head + 1) % QLEN;
    if (next != q_tail) { /* queue full: drop, the Pi times out and retries */
      q[q_head] = rx;
      q_head = next;
    }
    st = S_SOF;
    break;
  }
  }
}

bool proto_get(proto_frame_t *f)
{
  if (q_tail == q_head)
    return false;
  *f = q[q_tail];
  q_tail = (q_tail + 1) % QLEN;
  return true;
}

static void tx(uint8_t b)
{
  while (!LL_USART_IsActiveFlag_TXE_TXFNF(USART1));
  LL_USART_TransmitData8(USART1, b);
}

void proto_send(uint8_t cmd, const void *payload, uint8_t len)
{
  uint8_t hdr[2] = {cmd, len};
  uint8_t crc = proto_crc8(proto_crc8(0, hdr, 2), payload, len);
  tx(PROTO_SOF);
  tx(cmd);
  tx(len);
  for (uint8_t i = 0; i < len; i++)
    tx(((const uint8_t *)payload)[i]);
  tx(crc);
}

void proto_error(uint8_t cmd, uint8_t code)
{
  uint8_t p[2] = {cmd, code};
  proto_send(CMD_ERROR, p, 2);
}
