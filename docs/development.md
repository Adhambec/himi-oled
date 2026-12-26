# Development and verification

[Home](../README.md) · [Hardware](hardware.md) · [Installation](install.md)

## Build on a Linux PC

The runtime is C with Linux GPIO v2, evdev, procfs and sysfs. The application resolves libsystemd functions dynamically. The only direct linker dependency beyond libc is libdl. Development tests use the Python 3 standard library. A Linux machine with modern GPIO headers is required even when mocking the wiring.

```sh
sudo apt-get install build-essential linux-libc-dev python3 device-tree-compiler shellcheck
make
make test
make sanitize
shellcheck tools/*.sh tools/himi-oled-meter
sh tools/verify-service.sh
```

`make test` exercises mock GPIO transactions, controller RAM updates, routes, counters, processor and memory parsing, key timing, simulated probe interruptions, argument guards and the offline button tool. The synthetic device-tree test runs when `dtc` is installed. `make sanitize` repeats the C tests with address and undefined-behavior checks. The unit verifier uses a temporary root. It does not start a real service.

Regenerate the screenshot gallery with `make gallery`. The image comes from fixed sample data in [render-demo.c](../tools/render-demo.c) and the actual page renderer. Only the demo output should go into the gallery. Live `--preview` output contains local network details.

## Cross-compile for ARM64

Use a separate checkout or clean any host binaries before switching compilers. Choose a toolchain and sysroot compatible with the target's libc. On a Debian build PC, use the following commands.

```sh
sudo apt-get install gcc-aarch64-linux-gnu libc6-dev-arm64-cross
make clean
make CC=aarch64-linux-gnu-gcc
file build/himi-panel build/himi-hello
```

Both files should identify as AArch64 ELF executables. Copy the project folder with those two files in `build/` to the board over your existing trusted USB connection. Run the preflight from the [installation guide](install.md) there. A PC executable will fail with an exec format error. For a local rebuild on the modem use `make clean && make`.

### Reproduce the release executables

The first release uses Zig 0.13.0 to avoid depending on a recent host glibc. From a clean source directory, run the following commands.

```sh
mkdir -p prebuilt/arm64
zig cc -target aarch64-linux-gnu.2.31 -Isrc -std=gnu11 -Os -Wall -Wextra -Werror -s src/himi-panel.c -o prebuilt/arm64/himi-panel -ldl
zig cc -target aarch64-linux-gnu.2.31 -Isrc -std=gnu11 -Os -Wall -Wextra -Werror -s src/bc547-flash.c -o prebuilt/arm64/himi-hello -ldl
```

The ARM64 programs were run with QEMU user-mode emulation. The smoke tests covered CLI handling, board refusal and page output. The mock GPIO tests ran on ARM64 and x86-64. Emulation cannot validate electrical levels, timing on real wires, power consumption or enclosure temperature.

## How the original build works

| Layer | Implementation |
| --- | --- |
| Driver | [bc547-bus.h](../src/bc547-bus.h) requests both lines as inputs, verifies idle levels and switches to an initial low output at both transistor bases. It releases SDA during the ninth clock. |
| Display | [himi-panel.c](../src/himi-panel.c) sends the initial 1 KiB buffer, then transmits changed page windows. The small display offset changes once per minute. |
| Inputs | A confirmed GPIO37 key advances pages. Signals provide a software fallback. |
| Metrics | [panel-stats.h](../src/panel-stats.h) reads local counters and thermal zones. [panel-radio.h](../src/panel-radio.h) requests cached radio data via D-Bus. |
| Optional meter | [panel-meter.h](../src/panel-meter.h) reads two nftables byte counters using netlink. [himi-oled-meter](../tools/himi-oled-meter) creates them when requested. |
| Boot | The local installer binds the systemd service to the board during setup. The foreground commands require explicit wiring flags before driving GPIOs. |

In an early one-minute Home measurement before the optional meter was added, the original process used about 0.93 CPU seconds, roughly 1.55% of one core, and 2.57 MiB RSS. Physical bus timing, refresh frequency and page changes affect those numbers. Treat them as a single prototype observation. Recheck on your own hardware.

The original case used a cutout in front of the OLED. One unexpected shutdown occurred in the compact build. The documented 3.3 V supply and thermal precautions should be validated independently before packaging a replica.

## Sharing changes

Keep patches focused on the OLED hardware and dashboard. Include the PCB model, kernel version, display controller, address, test command and result. Document whether you used actual hardware or a simulation. Exclude raw logs, serial numbers, private addresses, device trees, passwords, SIM identifiers, calibration data, firmware and key material. Use synthetic values for tests.

The MIT license covers this project. The upstream OS image, tools and component documentation linked in the guides have their own terms.
