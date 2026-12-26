# HiMI OLED

An eight-page, on-device dashboard for the **HiMI HMUF02** 4G USB modem running Debian. A 0.96-inch OLED shows live download and upload rates, mobile signal, IP addresses, temperatures, CPU load and memory. Tap the existing button to change pages.

[Download the ARM64 bundle](https://github.com/Adhambec/himi-oled/releases/latest) · [Build and install](docs/install.md) · [Parts and wiring](docs/hardware.md) · [Button setup](docs/button.md) · [Controls and troubleshooting](docs/usage.md) · [MIT license](LICENSE)

![Eight OLED pages rendered from the dashboard code using example data](docs/screens.svg)

The demo uses sample addresses and readings. The physical panel determines the pixel colors.

> [!WARNING]
> The compact prototype ran hot and unexpectedly disconnected once. The cause remains unresolved. Check insulation, the supply and cooling before use. Stop if the case gets unusually hot or the device shuts down. Never wire a module’s pull-ups straight to the 1.8 V GPIOs. See the [hardware notes](docs/hardware.md).

## What you need

- A Debian-based HMUF02 reporting `HMUF02 4G Modem Stick`, with GPIO v2 and the shared UART disabled.
- A four-pin 128 × 64 SSD1306-compatible I²C breakout at `0x3C` with onboard pull-ups.
- Two BC547B NPN transistors, two 10 kΩ resistors, short insulated wires, a common ground and a regulated supply matched to the breakout.

For a tight case, you can [reuse fine copper wire from old earphones](docs/hardware.md#reusing-earphone-wire) for the short signal runs. Use thicker insulated copper wire for power and ground.

This is a write-only interface. The two transistors invert the signals, and the program compensates in software. The modem cannot read an ACK or detect a disconnected display. [Check your PCB and parts](docs/hardware.md) before soldering.

![HMUF02 GPIO0 and GPIO1 through two 10 kΩ resistors and BC547B transistors to the OLED](docs/wiring.svg)

<img src="docs/gpio-pads.png" alt="TX1 is above RX1 on the prototype. The separate GPIO pad is unused." width="245">

**Prototype pads** — TX1 is above RX1 in this photo. Leave the pad marked GPIO disconnected. Match the labels on your own board.

## Start with a software check

For an ARM64 modem with limited space, download the release bundle and follow the [prebuilt steps](docs/install.md#use-the-prebuilt-arm64-bundle). GitHub's automatic source archives contain source only.

On Linux, build and test the program without powering an OLED. On a development PC, the tests emulate the display and button.

```sh
git clone https://github.com/Adhambec/himi-oled.git
cd himi-oled
make
make test
```

On the target, with the display service stopped, `sudo ./build/himi-panel --check` reads the board model, UART state, controller and line availability. It does not request output lines. It cannot verify the wiring or power supply.

Follow the [installation guide](docs/install.md) for the four-second **HI** test, foreground run, optional mobile traffic counters, autostart and removal. The package contains no firmware or private device backups. No Android flashing step is needed if a compatible Debian system is already installed.

## The eight pages

| Page | What it shows |
| --- | --- |
| Home | Local time, Wi-Fi level, ↓ and ↑, Wi-Fi and USB addresses, cellular state and modem temperature |
| Speed | Active connection and large download and upload readings |
| CPU load | Overall load, four per-core bars, frequency and CPU temperature |
| RAM / storage | Used, available and total memory, and free space on the root filesystem |
| Data usage | Interface totals for mobile data and Wi-Fi |
| Wi-Fi | Signal quality, channel, frequency band and a large IP address |
| Mobile | Carrier, radio generation, registration state, signal and mobile IP |
| Modem | Large clock, uptime and modem temperature |

The program reads traffic counters without generating test traffic. It updates changed regions of the display and returns to Home after 20 seconds. [Command-line controls](docs/usage.md) also work without a physical button.

## Project files

| Path | Purpose |
| --- | --- |
| [src/](src/) | C driver, dashboard, font, metrics, D-Bus and netlink readers |
| [tools/](tools/) | Wiring probe, local installer, optional traffic counters, offline button tool and demo renderer |
| [systemd/](systemd/) | Startup unit bound locally to the device that passed setup |
| [tests/](tests/) | GPIO waveform, page, statistics, button and safety checks |
| [docs/](docs/) | Build notes, [parts list](docs/parts.csv), pin photo, wiring and troubleshooting |
| [Development](docs/development.md) | ARM64 builds, hardware-free tests and project scope |

The original setup was tested on one modified HMUF02. The portable version was tested on a Linux host and under ARM64 emulation. Other board revisions and long-term operation in a closed case still need validation.
