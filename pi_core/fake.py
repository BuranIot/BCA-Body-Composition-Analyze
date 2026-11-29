"""Fake STM32 that speaks the binary protocol over an in-memory 'serial port',
for running the backend on a PC (--fake). Measures a Cole-model body, or the
1 kohm reference when .load == "ref"; the 100 kHz path reads 3 % high so the
calibration correction has something to fix."""

import cmath
import math
import random
import struct
import threading
import time

import proto

FS = 170e6 / 106
RREF, G1, G2 = 1000.0, 2.984, 3.004
I_AMP = 0.4e-3  # excitation current amplitude, A


class FakeStm32:
    def __init__(self):
        self.reader = proto.Reader()
        self.out = []  # (ready_time, bytes)
        self.lock = threading.Condition()
        self.load = "body"
        self.amp, self.blocks = 1612, 64
        self.busy_until = 0.0
        self.sweep_cmd = None
        self._emit(proto.EVENT, bytes([proto.EVT_BOOT]), 0)

    # ---- serial-port interface ----
    def write(self, data):
        with self.lock:
            for cmd, p in self.reader.feed(data):
                self._handle(cmd, p)
            self.lock.notify_all()
        return len(data)

    def read(self, n, timeout=0.05):
        end = time.monotonic() + timeout
        with self.lock:
            while True:
                now = time.monotonic()
                ready = [o for o in self.out if o[0] <= now]
                if ready:
                    self.out = [o for o in self.out if o[0] > now]
                    return b"".join(b for _, b in ready)  # may exceed n; Stm32.recv copes
                nxt = min((o[0] for o in self.out), default=end)
                if now >= end:
                    return b""
                self.lock.wait(min(end, nxt) - now)

    def close(self):
        pass

    # ---- device model ----
    def _emit(self, cmd, payload, delay):
        self.out.append((time.monotonic() + delay, proto.frame(cmd, payload)))

    def _z(self, f):
        if self.load == "ref":
            z = complex(RREF, 0)
        else:
            z = 480 + (700 - 480) / (1 + (1j * f / 50e3) ** 0.75)
        z *= 1.03 if f > 75e3 else 1.0
        return z * (1 + random.gauss(0, 2e-4))

    def _result(self, hz):
        n = max(8, min(400, round(FS / hz)))
        f = round(FS / n)
        v2 = complex(I_AMP * RREF * G2, 0)
        v1 = I_AMP * self._z(f) * G1
        return f, v1, v2

    def _pack(self, f, v1, v2):
        return struct.pack("<IffffH", f, v1.real, v1.imag, v2.real, v2.imag, 0)

    def _wave(self, f, v1, n=100):
        n_pts = FS / f
        step = max(1, int(5 * n_pts / n))
        amp = abs(v1) / (3.3 / 4095)
        ph = cmath.phase(v1)
        w = [int(amp * math.sin(2 * math.pi * i * step / n_pts + ph)) for i in range(n)]
        return w, round(step * 1e9 / FS)

    def _handle(self, cmd, p):
        now = time.monotonic()
        busy = max(0.0, self.busy_until - now)
        if cmd == proto.STOP:
            if self.sweep_cmd is not None and busy > 0:
                # drop the sweep points not sent yet
                self.out = [o for o in self.out if o[0] <= now]
                self._emit(proto.ERROR, bytes([self.sweep_cmd, proto.ERR_ABORTED]), 0.05)
                self.busy_until = now
            self.sweep_cmd = None
            self._emit(proto.reply(cmd), b"", 0.06)
            return
        if busy > 0:
            self._emit(proto.ERROR, bytes([cmd, proto.ERR_BUSY]), 0.005)
            return
        t_block = 0.012  # s per averaged block, ~ like the real 1.3 ms capture + DFT
        if cmd == proto.PING:
            self._emit(proto.reply(cmd), b"", 0.005)
        elif cmd == proto.GET_INFO:
            uid = bytes(range(12))
            self._emit(proto.reply(cmd), bytes([1, 0, 0, 1]) + uid + struct.pack("<fff", RREF, G1, G2), 0.005)
        elif cmd == proto.GET_STATUS:
            self._emit(proto.reply(cmd), bytes([0, 0, 0]), 0.005)
        elif cmd == proto.SELF_TEST:
            self._emit(proto.reply(cmd), bytes([0x0F]) + struct.pack("<H", 1650), 0.1)
        elif cmd == proto.ECHO:
            self._emit(proto.reply(cmd), p, 0.005)
        elif cmd in (proto.SET_AMPLITUDE, proto.SET_AVERAGING):
            v = struct.unpack("<H", p)[0]
            if cmd == proto.SET_AMPLITUDE:
                self.amp = max(50, min(3000, v))
                v = self.amp
            else:
                self.blocks = v
            self._emit(proto.reply(cmd), struct.pack("<H", v), 0.005)
        elif cmd == proto.GET_AMPLITUDE:
            self._emit(proto.reply(cmd), struct.pack("<H", self.amp), 0.005)
        elif cmd == proto.GET_AVERAGING:
            self._emit(proto.reply(cmd), struct.pack("<H", self.blocks), 0.005)
        elif cmd in (proto.SAVE_CONFIG, proto.RESET, proto.DAC_ON, proto.DAC_OFF):
            self._emit(proto.reply(cmd), b"", 0.01)
        elif cmd == proto.MEASURE:
            hz, blocks = struct.unpack("<IH", p)
            f, v1, v2 = self._result(hz)
            d = 0.05 + (blocks or self.blocks) * t_block
            self.busy_until = now + d
            self._emit(proto.reply(cmd), self._pack(f, v1, v2), d)
        elif cmd == proto.SWEEP:
            n = p[0]
            freqs = struct.unpack(f"<{n}I", p[1:1 + 4 * n])
            blocks = struct.unpack("<H", p[1 + 4 * n:3 + 4 * n])[0] or self.blocks
            d = 0.0
            for i, hz in enumerate(freqs):
                f, v1, v2 = self._result(hz)
                d += 0.05 + blocks * t_block
                w, per = self._wave(f, v1)
                payload = bytes([i, n]) + self._pack(f, v1, v2) + bytes([len(w)]) + struct.pack("<I", per)
                self._emit(proto.reply(cmd), payload + struct.pack(f"<{len(w)}h", *w), d)
            self.busy_until = now + d
            self.sweep_cmd = cmd
        elif cmd == proto.CONTACT:
            f, v1, v2 = self._result(struct.unpack("<I", p)[0])
            self._emit(proto.reply(cmd), struct.pack("<IffH", f, abs(v1), abs(v2), 0), 0.1)
        elif cmd == proto.GET_WAVE:
            f, v1, _ = self._result(50000)
            w, per = self._wave(f, v1, min(p[1], 120))
            self._emit(proto.reply(cmd), bytes([p[0], len(w)]) + struct.pack("<I", per) + struct.pack(f"<{len(w)}h", *w), 0.005)
        elif cmd == proto.READ_ADC:
            self._emit(proto.reply(cmd), struct.pack("<HH", 1650, 2048), 0.005)
        else:
            self._emit(proto.ERROR, bytes([cmd, proto.ERR_UNKNOWN]), 0.005)
