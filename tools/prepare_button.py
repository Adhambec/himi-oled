#!/usr/bin/env python3
"""Prepare a separate HMUF02 GPIO37 DTB candidate. Never install or reboot."""
import argparse
from pathlib import Path
import os
import stat
import struct
import sys

PIN = "/soc@0/pinctrl@1000000"
BUTTON = PIN + "/button-default-state"
KEY = "/gpio-keys/button-restart"


def require(test, message):
    if not test:
        raise ValueError(message)


def parse(blob):
    """Return property offsets. Only flattened device trees with the v17 layout."""
    require(len(blob) >= 40, "truncated header")
    magic, total, off, strings, _, version, _, _, ssize, size = struct.unpack_from(">10I", blob)
    end = off + size
    require(magic == 0xD00DFEED and version == 17, "expected a v17 DTB file")
    require(40 <= off < end <= strings and strings + ssize <= total == len(blob),
            "unexpected block sizes, order or trailing data")
    table = blob[strings:strings + ssize]
    props, stack = {}, []
    while off + 4 <= end:
        token, = struct.unpack_from(">I", blob, off)
        off += 4
        if token == 1:
            stop = blob.index(b"\0", off, end)
            name = blob[off:stop].decode("ascii")
            require("/" not in name and bool(name) == bool(stack), "invalid node name")
            stack.append(name)
            off = (stop + 4) & ~3
        elif token == 2:
            require(stack, "bad nesting")
            stack.pop()
        elif token == 3:
            require(stack and off + 8 <= end, "invalid property")
            length, nameoff = struct.unpack_from(">II", blob, off)
            off += 8
            require(off + length <= end, "bad property size")
            name = table[nameoff:table.index(b"\0", nameoff)].decode("ascii")
            key = ("/".join(stack) or "/", name)
            require(key not in props, "ambiguous property")
            props[key] = (blob[off:off + length], off)
            off = (off + length + 3) & ~3
        elif token == 4:
            continue
        elif token == 9:
            require(not stack and props, "incomplete device tree")
            return table, props
        else:
            raise ValueError("unknown device tree token")
    raise ValueError("missing device tree end")


def patch(blob):
    table, props = parse(blob)

    def val(node, name):
        require((node, name) in props, f"missing {node} {name}")
        return props[node, name][0]

    require(val("/", "model") == b"HMUF02 4G Modem Stick\0", "different board model")
    require(val("/soc@0/serial@78af000", "status") == b"disabled\0", "UART not disabled")
    require(val(BUTTON, "pins") == b"gpio37\0" and val(BUTTON, "function") == b"gpio\0",
            "different button pins")
    phandle = val(PIN, "phandle")
    pinref = val(BUTTON, "phandle")
    require(len(phandle) == len(pinref) == 4 and val("/gpio-keys", "pinctrl-0") == pinref,
            "different pinctrl reference")
    require(val(KEY, "linux,code") == struct.pack(">I", 408), "expected KEY_RESTART")
    require(val(KEY, "gpios") == phandle + struct.pack(">II", 37, 1),
            "expected active-low GPIO37; already changed or incompatible")
    require(val(BUTTON, "bias-pull-up") == b"" and (BUTTON, "bias-pull-down") not in props,
            "expected a single pull-up")
    # Reuse an existing name in the strings block. Preserve layout, size, all
    # phandles and all other properties, including board-specific values.
    target = table.find(b"bias-pull-down\0")
    require(target >= 0, "no existing pull-down name in this tree")
    result = bytearray(blob)
    struct.pack_into(">I", result, props[BUTTON, "bias-pull-up"][1] - 4, target)
    struct.pack_into(">I", result, props[KEY, "gpios"][1] + 8, 0)
    expected = {k: v for k, (v, _) in props.items()}
    expected[BUTTON, "bias-pull-down"] = expected.pop((BUTTON, "bias-pull-up"))
    expected[KEY, "gpios"] = phandle + struct.pack(">II", 37, 0)
    _, actual = parse(bytes(result))
    require(expected == {k: v for k, (v, _) in actual.items()}, "verification failed")
    return bytes(result)


def prepare(source, dest):
    for path in (source, dest):
        resolved = path.resolve()
        require(not any(p in resolved.parents for p in map(Path, ["/boot", "/dev", "/sys", "/proc"])),
                "use ordinary offline copies outside system directories")
    meta = source.stat()
    require(stat.S_ISREG(meta.st_mode) and meta.st_size <= 4 * 1024 * 1024, "expected a small regular DTB")
    data = patch(source.read_bytes())
    with os.fdopen(os.open(dest, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), "wb") as f:
        f.write(data)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("original", type=Path)
    parser.add_argument("candidate", type=Path)
    args = parser.parse_args()
    try:
        prepare(args.original, args.candidate)
    except (OSError, ValueError, struct.error) as error:
        sys.exit(f"Refused: {error}")
    print("Created a private candidate only. GPIO37 is active-high with pull-down. Boot files untouched.")
