"""HMUF02 only. DC check for two inverting BC547B stages, no display commands.

GPIO0/TX1 -> 10k -> Q1 base (collector SCL), GPIO1/RX1 -> 10k -> Q2
base (collector SDA). Both emitters go to GND. Never run on bare I2C pins.
"""
import fcntl
import os
from pathlib import Path
import signal
import struct
import sys
import time


# Linux GPIO v2 ABI on little-endian arm64. Offsets here are in gpiochip0.
CHIP_INFO = 0x8044B401
GET_LINE = 0xC250B407
GET_VALUES = 0xC010B40E
CONFIGURE = 0xC110B40D
SET_VALUES = 0xC010B40F
INPUT, OUTPUT, INITIAL_VALUES = 4, 8, 2
TX, RX = 1, 2
BOTH = TX | RX
DT = Path("/sys/firmware/devicetree/base")


def claim():
    if (os.uname().machine != "aarch64" or sys.byteorder != "little"
            or (DT / "model").read_bytes() != b"HMUF02 4G Modem Stick\0"
            or (DT / "soc@0/serial@78af000/status").read_bytes() != b"disabled\0"):
        raise RuntimeError("HMUF02 model or UART configuration mismatch")
    with open("/dev/gpiochip0", "rb", buffering=0) as chip:
        info = bytearray(68)
        fcntl.ioctl(chip, CHIP_INFO, info)
        _, label, count = struct.unpack("<32s32sI", info)
        if label.rstrip(b"\0") != b"1000000.pinctrl" or count != 122:
            raise RuntimeError("Unexpected GPIO controller")
        # Request both pins as inputs first. A busy line fails the whole request.
        req = bytearray(592)
        struct.pack_into("<II", req, 0, 0, 1)
        struct.pack_into("<32sQ", req, 256, b"himi-bc547-test", INPUT)
        struct.pack_into("<I", req, 560, 2)
        fcntl.ioctl(chip, GET_LINE, req)
        fd = struct.unpack_from("<i", req, 588)[0]
        try:
            v = bytearray(struct.pack("<QQ", 0, BOTH))
            fcntl.ioctl(fd, GET_VALUES, v)
            if struct.unpack_from("<Q", v)[0]:
                raise RuntimeError("Unexpected voltage on an input. Check the wiring.")
            return fd
        except BaseException:
            os.close(fd)
            raise


def configure(fd, output):
    conf = bytearray(272)
    struct.pack_into("<Q", conf, 0, OUTPUT if output else INPUT)
    if output:
        # Both bases start low. Both collectors are then pulled up by the OLED.
        struct.pack_into("<I", conf, 8, 1)
        struct.pack_into("<I4xQQ", conf, 32, INITIAL_VALUES, 0, BOTH)
    fcntl.ioctl(fd, CONFIGURE, conf)


def set_bases(fd, bits):
    fcntl.ioctl(fd, SET_VALUES, struct.pack("<QQ", bits, BOTH))


def measure(fd, delay=time.sleep):
    state = 0
    try:
        configure(fd, True)
        # Change SDA only with SCL low. Do not issue START, STOP or display data.
        for cycle in range(1, 4):
            for bits in (0, TX, BOTH, TX):
                set_bases(fd, bits)
                state = bits
                scl = "LOW" if bits & TX else "HIGH"
                sda = "LOW" if bits & RX else "HIGH"
                print(f"{cycle}/3   SCL {scl:6}   SDA {sda:6}   (expected)", flush=True)
                delay(4)
    finally:
        try:
            if state == BOTH:
                set_bases(fd, TX)
            set_bases(fd, 0)
        finally:
            configure(fd, False)


def stop(*_):
    raise KeyboardInterrupt


if __name__ == "__main__":
    if sys.argv[1:] != ["--bc547"]:
        sys.exit("Two 10k base resistors and BC547B stages required. Use --bc547.")
    for sig in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP):
        signal.signal(sig, stop)
    try:
        pins = claim()
        try:
            measure(pins)
        finally:
            os.close(pins)
    except KeyboardInterrupt:
        sys.exit(130)
    except (OSError, RuntimeError) as error:
        sys.exit(str(error))
