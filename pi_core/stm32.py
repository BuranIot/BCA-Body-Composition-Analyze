"""STM32 analyzer client: one method per protocol command."""

import struct
import threading
import time
from dataclasses import dataclass, field

import proto


class DeviceError(Exception):
    def __init__(self, msg, code=None):
        super().__init__(msg)
        self.code = code


class Aborted(DeviceError):
    pass


@dataclass
class Point:
    freq_hz: int
    v1: complex  # volts at ADC1 (body channel)
    v2: complex  # volts at ADC2 (Rref channel), phase 0
    clip: int
    wave: list = field(default_factory=list)  # V1 samples, ADC codes - midscale
    wave_period_ns: int = 0


@dataclass
class Info:
    fw: str
    hw_rev: int
    uid: str
    rref: float
    gain_v1: float
    gain_v2: float


RESULT = struct.Struct("<IffffH")  # freq, v1 re, v1 im, v2 re, v2 im, clip


def _point(b):
    f, a, b_, c, d, clip = RESULT.unpack(b[:22])
    return Point(f, complex(a, b_), complex(c, d), clip)


class Stm32:
    """stream: anything with read(n) honoring a timeout and write(bytes),
    e.g. serial.Serial or fake.FakeStm32."""

    def __init__(self, stream):
        self.s = stream
        self.reader = proto.Reader()
        self.pending = []
        self.wlock = threading.Lock()
        self.events = []

    @classmethod
    def open(cls, port, baud):
        import serial  # only needed with real hardware

        try:
            s = serial.Serial(port, baud, timeout=0.05)
        except serial.SerialException as e:
            raise DeviceError(str(e)) from e
        s.reset_input_buffer()
        return cls(s)

    def close(self):
        try:
            self.s.close()
        except Exception:
            pass

    # ---- framing ----
    def send(self, cmd, payload=b""):
        with self.wlock:
            self.s.write(proto.frame(cmd, payload))

    def recv(self, timeout):
        """Next frame (cmd, payload); EVENT frames are logged and skipped."""
        end = time.monotonic() + timeout
        while True:
            while self.pending:
                cmd, p = self.pending.pop(0)
                if cmd == proto.EVENT:
                    self.events.append(p[0] if p else 0)
                    continue
                return cmd, p
            if time.monotonic() > end:
                raise DeviceError("No response from the analyzer")
            try:
                data = self.s.read(256)
            except Exception as e:  # serial port unplugged
                raise DeviceError(str(e)) from e
            self.pending += self.reader.feed(data)

    def expect(self, cmd, timeout):
        """Wait for the reply to cmd, raising on its ERROR frame."""
        while True:
            rc, p = self.recv(timeout)
            if rc == proto.reply(cmd):
                return p
            if rc == proto.ERROR and len(p) >= 2 and p[0] == cmd:
                code = p[1]
                text = proto.ERROR_TEXT.get(code, f"error 0x{code:02x}")
                raise (Aborted if code == proto.ERR_ABORTED else DeviceError)(text, code)
            # stale reply from an earlier, timed-out command: ignore

    def transact(self, cmd, payload=b"", timeout=0.5):
        self.send(cmd, payload)
        return self.expect(cmd, timeout)

    # ---- system ----
    def ping(self):
        self.transact(proto.PING)

    def info(self):
        p = self.transact(proto.GET_INFO)
        rref, g1, g2 = struct.unpack("<fff", p[16:28])
        return Info(f"{p[0]}.{p[1]}.{p[2]}", p[3], p[4:16].hex(), rref, g1, g2)

    def status(self):
        p = self.transact(proto.GET_STATUS)
        return {"state": p[0], "flags": p[1], "last_error": p[2]}

    def reset(self):
        self.transact(proto.RESET)

    def self_test(self):
        p = self.transact(proto.SELF_TEST, timeout=2)
        return {"flags": p[0], "vmid_mv": struct.unpack("<H", p[1:3])[0]}

    def echo(self, data):
        return self.transact(proto.ECHO, data)

    # ---- configuration ----
    def set_amplitude(self, mvpp):
        return struct.unpack("<H", self.transact(proto.SET_AMPLITUDE, struct.pack("<H", mvpp)))[0]

    def get_amplitude(self):
        return struct.unpack("<H", self.transact(proto.GET_AMPLITUDE))[0]

    def set_averaging(self, blocks):
        return struct.unpack("<H", self.transact(proto.SET_AVERAGING, struct.pack("<H", blocks)))[0]

    def get_averaging(self):
        return struct.unpack("<H", self.transact(proto.GET_AVERAGING))[0]

    def save_config(self):
        self.transact(proto.SAVE_CONFIG, timeout=2)

    # ---- measurement ----
    def measure(self, freq_hz, blocks=0):
        return _point(self.transact(proto.MEASURE, struct.pack("<IH", freq_hz, blocks), timeout=10))

    def sweep(self, freqs, blocks=0, on_point=None):
        """Returns a Point per frequency; on_point(index, point) as each arrives."""
        payload = bytes([len(freqs)]) + b"".join(struct.pack("<I", f) for f in freqs)
        self.send(proto.SWEEP, payload + struct.pack("<H", blocks))
        points = []
        for _ in freqs:
            p = self.expect(proto.SWEEP, timeout=10)
            pt = _point(p[2:24])
            if len(p) >= 29:
                n = p[24]
                pt.wave_period_ns = struct.unpack("<I", p[25:29])[0]
                pt.wave = list(struct.unpack(f"<{n}h", p[29:29 + 2 * n]))
            points.append(pt)
            if on_point:
                on_point(p[0], pt)
        return points

    def contact(self, freq_hz):
        f, v1, v2, clip = struct.unpack("<IffH", self.transact(proto.CONTACT, struct.pack("<I", freq_hz), timeout=3))
        return f, v1, v2, clip

    def stop(self):
        """Safe to call from another thread while sweep()/measure() waits."""
        self.send(proto.STOP)

    def get_wave(self, channel=0, n=100):
        p = self.transact(proto.GET_WAVE, bytes([channel, n]))
        cnt = p[1]
        period = struct.unpack("<I", p[2:6])[0]
        return list(struct.unpack(f"<{cnt}h", p[6:6 + 2 * cnt])), period

    # ---- debug ----
    def dac_on(self, freq_hz):
        self.transact(proto.DAC_ON, struct.pack("<I", freq_hz))

    def dac_off(self):
        self.transact(proto.DAC_OFF)

    def read_adc(self, channel):
        mv, raw = struct.unpack("<HH", self.transact(proto.READ_ADC, bytes([channel]), timeout=1))
        return mv, raw
