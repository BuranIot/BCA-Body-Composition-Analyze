/* Binary UART protocol to the Pi, see docs/uart-protocol.md.
 * Frame: 0xAA | CMD | LEN | PAYLOAD[LEN] | CRC8(CMD..PAYLOAD), poly 0x07. */
#ifndef PROTO_H
#define PROTO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PROTO_SOF 0xAA

enum {
  CMD_PING = 0x01, CMD_GET_INFO = 0x02, CMD_GET_STATUS = 0x03, CMD_RESET = 0x04,
  CMD_SELF_TEST = 0x05, CMD_ECHO = 0x06,
  CMD_SET_AMPLITUDE = 0x10, CMD_GET_AMPLITUDE = 0x11, CMD_SET_AVERAGING = 0x12,
  CMD_GET_AVERAGING = 0x13, CMD_SAVE_CONFIG = 0x14,
  CMD_MEASURE = 0x20, CMD_SWEEP = 0x21, CMD_CONTACT = 0x22, CMD_STOP = 0x23, CMD_GET_WAVE = 0x24,
  CMD_DAC_ON = 0x30, CMD_DAC_OFF = 0x31, CMD_READ_ADC = 0x32,
  CMD_EVENT = 0x7E, CMD_ERROR = 0xFF,
};
#define REPLY(cmd) ((uint8_t)((cmd) | 0x80))

enum {
  ERR_CRC = 0x01, ERR_UNKNOWN = 0x02, ERR_LEN = 0x03, ERR_RANGE = 0x04, ERR_BUSY = 0x05,
  ERR_OVERRUN = 0x06, ERR_ABORTED = 0x07, ERR_HW = 0x08,
};
enum { EVT_BOOT = 0x01 };

typedef struct {
  uint8_t cmd, len;
  bool crc_ok;
  uint8_t data[255];
} proto_frame_t;

/* USART1 RX interrupt: feed every received byte */
void proto_rx_byte(uint8_t b);
/* Next complete frame, if any (main loop) */
bool proto_get(proto_frame_t *f);
/* Blocking transmit (main loop only) */
void proto_send(uint8_t cmd, const void *payload, uint8_t len);
void proto_error(uint8_t cmd, uint8_t code);
uint8_t proto_crc8(uint8_t crc, const uint8_t *p, size_t n);

#endif
