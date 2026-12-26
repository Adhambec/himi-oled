# Use the existing RESET button

[Home](../README.md) · [Installation](install.md)

The button is optional. The dashboard can switch pages with systemd signals even if this guide does not apply to your hardware.

## Normal operation

1. Leave RESET released while plugging in USB. Holding RESET during power-up can start a recovery mode.
2. Wait for the Home screen and the boxed **+**. The driver has then exclusively acquired a device named `GPIO Buttons` that exposes only `KEY_RESTART`.
3. On a confirmed matching board, tap RESET briefly and release it. Each tap advances one page. Home returns after 20 seconds of inactivity. Avoid long presses.

Some revisions have a physical reset circuit. Do not press an unknown button as a test. If the plus is missing, the dashboard is stopped or a tap reboots the device, use software controls.

```sh
sudo systemctl kill --kill-whom=main -s USR1 himi-panel.service
sudo systemctl kill --kill-whom=main -s USR2 himi-panel.service
```

The first command advances one page. The second returns home.

## When a tap does nothing

Check the service logs and input path.

```sh
sudo journalctl -b -u himi-panel.service -n 30 --no-pager
ls -l /dev/input/by-path/platform-gpio-keys-event
```

The prototype showed the plus even before its button worked. On this particular board GPIO37 needed **active-high with a pull-down**. The original tree selected active-low with a pull-up. Other revisions may differ. The software checks for GPIO37, the Linux key code 408 and an exclusive key device. It never grabs a keyboard or a PMIC power button.

## Optional offline candidate

**Skip this section if the button works.** A wrong device tree can prevent booting. Keep a verified backup of your own boot files off the modem and prepare a working recovery method. Never install a DTB from another modem.

The reference path was `/boot/dtbs/qcom/msm8916-hmuf02.dtb`. Verify which file your bootloader actually uses. Copy your own file to a private working directory on a Linux computer. Keep an untouched original outside this repository. Treat every DTB and its decompiled text as private.

From the source directory, with `original.dtb` already in your private working directory, run the following.

```sh
work="$HOME/himi-private"
python3 tools/prepare_button.py "$work/original.dtb" "$work/candidate.dtb"
```

The tool accepts a matching v17 tree, checks the model, UART state, pin controller references, button function, key code and original polarity, then writes an exclusive new file. It preserves all other properties, including any identifiers. It refuses existing destinations, the usual live boot directories and already-modified trees. The tool does not install anything or reboot.

To review the change locally, use `dtc` from `device-tree-compiler`.

```sh
umask 077
dtc -q -I dtb -O dts -s "$work/original.dtb" > "$work/before.dts"
dtc -q -I dtb -O dts -s "$work/candidate.dtb" > "$work/after.dts"
diff -u "$work/before.dts" "$work/after.dts"
```

Expect only `bias-pull-up` changing to `bias-pull-down` on the button pin state and the last GPIO flag changing from 1 to 0 on `button-restart`. Stop on any other difference. Use the documented boot update and recovery process for your exact firmware. Restoring the original boot file reverses a manual installation. Removing the OLED service will not undo a change to the bootloader's files.
