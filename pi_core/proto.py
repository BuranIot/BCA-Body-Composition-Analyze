"""Binary UART protocol to the STM32 (docs/uart-protocol.md).

Frame: 0xAA | CMD | LEN | PAYLOAD[LEN] | CRC8(CMD, LEN, PAYLOAD), poly 0x07.
"""

SOF = 0xAA

PING, GET_INFO, GET_STATUS, RESET, SELF_TEST, ECHO = 0x01, 0x02, 0x03, 0x04, 0x05, 0x06
SET_AMPLITUDE, GET_AMPLITUDE, SET_AVERAGING, GET_AVERAGING, SAVE_CONFIG = 0x10, 0x11, 0x12, 0x13, 0x14
MEASURE, SWEEP, CONTACT, STOP, GET_WAVE = 0x20, 0x21, 0x22, 0x23, 0x24
DAC_ON, DAC_OFF, READ_ADC = 0x30, 0x31, 0x32
EVENT, ERROR = 0x7E, 0xFF

ERR_CRC, ERR_UNKNOWN, ERR_LEN, ERR_RANGE, ERR_BUSY, ERR_OVERRUN, ERR_ABORTED, ERR_HW = range(1, 9)
ERROR_TEXT = {
    ERR_CRC: "bad CRC",
    ERR_UNKNOWN: "unknown command",
    ERR_LEN: "bad length",
    ERR_RANGE: "parameter out of range",
    ERR_BUSY: "busy",
    ERR_OVERRUN: "ADC overrun",
    ERR_ABORTED: "aborted",
    ERR_HW: "DAC/ADC/flash fault",
}
EVT_BOOT = 0x01


def reply(cmd):
    return cmd | 0x80


def crc8(data, crc=0):
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = ((crc << 1) ^ 0x07) & 0xFF if crc & 0x80 else (crc << 1) & 0xFF
    return crc


def frame(cmd, payload=b""):
    if len(payload) > 255:
        raise ValueError("payload too long")
    body = bytes([cmd, len(payload)]) + bytes(payload)
    return bytes([SOF]) + body + bytes([crc8(body)])


class Reader:
    """Byte stream -> frames. Bytes before 0xAA are skipped; a bad CRC makes
    it resync from the byte after that 0xAA."""

    def __init__(self):
        self.buf = bytearray()

    def feed(self, data):
        """Returns a list of (cmd, payload) for every complete valid frame."""
        self.buf += data
        out = []
        while True:
            i = self.buf.find(SOF)
            if i < 0:
                self.buf.clear()
                return out
            del self.buf[:i]
            if len(self.buf) < 4 or len(self.buf) < 4 + self.buf[2]:
                return out
            n = self.buf[2]
            body = bytes(self.buf[1:3 + n])
            if crc8(body) == self.buf[3 + n]:
                out.append((body[0], body[2:]))
                del self.buf[:4 + n]
            else:
                del self.buf[:1]
