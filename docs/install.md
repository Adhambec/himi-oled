# Install on a Debian HMUF02

[Home](../README.md) · [Wiring](hardware.md) · [Controls](usage.md)

## 1. Establish compatibility

Start with a working Debian ARM64 installation and shell access over USB. The reference project used the HMUF02 Linux image from [OpenStick Installer v0.0.7](https://github.com/Basistiy/openstick-installer/releases/tag/v0.0.7). The dashboard is a separate application. Installing Linux on a stock Android device can erase its data and can leave it unable to boot. Identify the PCB, back up that specific unit and confirm a recovery method before considering any OS migration.

No firmware, eMMC image, SIM data, modem calibration files or ready-to-flash boot files are included. This project does not change APNs, Wi-Fi credentials, network sharing or radio modes.

Run these read-only checks on the modem with the OLED disconnected.

```sh
uname -m
tr -d '\000' < /sys/firmware/devicetree/base/model
echo
tr -d '\000' < /sys/firmware/devicetree/base/soc@0/serial@78af000/status
echo
ls -l /dev/gpiochip0
```

Expect `aarch64`, `HMUF02 4G Modem Stick`, `disabled` and a GPIO controller. The program checks for the `1000000.pinctrl` label, 122 lines, free offsets 0 and 1, and the [GPIO v2 API](https://docs.kernel.org/userspace-api/gpio/chardev.html). Stop if the checks fail. Never disable an unknown UART or a console just to pass them.

## 2. Get the programs

### Use the prebuilt ARM64 bundle

Download the [release asset](https://github.com/Adhambec/himi-oled/releases/latest) named `himi-oled-v0.1.0-arm64.zip` and its `SHA256SUMS` file into the same directory on your Linux PC. Check the archive, extract it and transfer the entire `himi-oled` folder over your existing trusted connection.

```sh
sha256sum -c SHA256SUMS
unzip himi-oled-v0.1.0-arm64.zip
```

On the ARM64 board, enter the transferred folder and copy the two executables into place as your regular user. Then continue to step 3. This path does not require a compiler on the modem.

```sh
cd himi-oled
mkdir -p build
install -m 0755 prebuilt/arm64/himi-panel prebuilt/arm64/himi-hello build/
```

The programs target little-endian ARM64 Linux with glibc. Check the source and build locally if you prefer. A different architecture or an incompatible C library requires a separate build.

### Build from source

On Debian, the C build needs a compiler, libc development files, Linux headers and make. Python 3 is used by the optional probe, demo and host tests. If missing, install the build dependencies on the chosen build machine.

```sh
sudo apt-get update
sudo apt-get install --no-install-recommends build-essential linux-libc-dev python3 git
git clone https://github.com/Adhambec/himi-oled.git
cd himi-oled
make
```

If you downloaded the source ZIP, extract it and run `make` in the directory containing the Makefile. To avoid compiling on a small modem, follow the [cross-build instructions](development.md). No package manager runs inside the installer.

The display uses the system clock and time zone. NetworkManager, ModemManager and `libsystemd.so.0` provide optional signal, channel, carrier and registration details. This software does not install or start network managers. Standard interface counters still work when the D-Bus services are unavailable.

## 3. Check before driving the pins

Run these on the target. Stop any older dashboard first.

```sh
sudo ./build/himi-panel --check
./build/himi-panel --preview | head -n 1
```

The first command queries GPIO metadata. The second prints current telemetry and renders the pages in memory. It may reveal local IP addresses. Keep the output private. Neither command drives GPIOs. A passing check cannot establish board pin placement or electrical safety.

Power down and disconnect all sources before attaching the [two transistor stages and display](hardware.md). Make sure TX1 and RX1 are used only by this circuit. Keep RESET released during USB connection and boot.

## 4. Run the short bench test

With the circuit verified and the service stopped, run the following command once.

```sh
sudo ./build/himi-hello --brief-bc547
```

Look for **HI** for about four seconds, followed by a blank display. If the message did not appear, stop and use [troubleshooting](usage.md). No acknowledgement comes back to the modem.

On a stable build, run the dashboard in the foreground. Stop with Ctrl+C before proceeding.

```sh
sudo ./build/himi-panel --bc547
```

The time and readings should appear. The boxed plus means the program acquired the dedicated button. See [button setup](button.md) before using RESET. If your device heats up unusually, disconnects or restarts, stop testing and inspect the hardware before using it again.

## 5. Install and start

After a successful bench test, choose **one** install command.

```sh
sudo sh tools/setup.sh install --bc547
```

For systems where `wwan0` reports zero bytes even with an active transfer, the following alternative enables [optional nftables counters](usage.md). It requires an existing `wwan0` and `/usr/sbin/nft`.

```sh
sudo sh tools/setup.sh install --bc547 --meter
```

Setup checks the board, refuses an existing installation and copies files into `/usr/local/libexec/himi-oled` and `/etc/systemd/system/himi-panel.service`. It stores a private copy of the local board identifier in `/etc/himi-oled/approved-board` for the startup check. No identifier is sent to GitHub. The unit uses root privileges for GPIO and input access. Review all scripts before using sudo.

The installer leaves the service stopped. Start it explicitly when ready.

```sh
sudo systemctl enable --now himi-panel.service
systemctl is-active himi-panel.service
sudo journalctl -u himi-panel.service -b -n 20 --no-pager
```

Do not run another probe or panel instance while the service is active. The GPIO request is exclusive.

## 6. Stop, remove or upgrade

To temporarily stop the dashboard and release GPIOs, run `sudo systemctl stop himi-panel.service`. To disable it across reboots, run `sudo systemctl disable --now himi-panel.service`.

To remove a version installed by this repository, use the matching checkout.

```sh
sudo sh tools/setup.sh remove
```

The removal command requires its own installation marker. It leaves boot files and user drop-ins alone. Optional in-memory counters normally disappear at reboot. See [counter removal](usage.md) if needed. For an upgrade, remove the previous version using its installer, rebuild the new checkout, verify it and install again. Back up any local changes first.

Earlier hand-installed prototypes may use `/usr/local/bin/himi-panel` or a separate service drop-in. The installer stops if it finds those paths. Review and archive the old unit and executable separately. Do not install two services onto the same GPIO lines.
