# Hardware and wiring

[Home](../README.md) · [Parts list (CSV)](parts.csv) · [Installation](install.md)

## Choose the board and display

The reference build is a HiMI HMUF02 using an MSM8916 and a four-pin SSD1306-compatible 128 × 64 breakout. Verify the **model string and board markings**. Look-alike USB sticks can have different GPIOs, power rails or reset circuitry. The dashboard assumes a dedicated write-only display with address `0x3C`, sent as byte `0x78` on the wire.

| Quantity | Part | Check before assembly |
| --- | --- | --- |
| 1 | HMUF02 modem | Debian with a disabled TX1/RX1 UART. Keep the antenna and factory heat spreaders in place. |
| 1 | 0.96-inch OLED module | I²C, four pins, 3.3 V input rating, compatible onboard pull-ups |
| 2 | BC547B NPN transistors | Identify collector (C), base (B) and emitter (E) from your supplier's drawing. |
| 2 | 10 kΩ resistors | Fit one in each base lead. Ordinary resistors have no polarity. |
| 1 | Regulated 3.3 V source | Use a supply rated for the module under load. Join grounds and keep positive rails separate. |
| As needed | Insulated wire, heat shrink, strain relief, USB data cable | No exposed wire under the OLED or next to the RF shield |
| Bench | Multimeter, fine-tip iron, flux, tweezers, magnifier | Disconnect all power before soldering or checking continuity. |

### Locate the pads

<img src="gpio-pads.png" width="310" alt="Close-up of TX1 above RX1. A third pad marked GPIO is below and to the left of TX1.">

In this close-up, TX1 is above RX1. Leave the separate pad marked GPIO alone. Find a verified GND pad on your board. TX0 and RX0 are unused. Follow the printed labels if your board is rotated.

### Match the display header

These two examples were photographed with the glass facing the viewer and the pins at the top. Read the labels on your actual module before connecting power.

| Position from the left | Blue sample | Black sample | Connection |
| --- | --- | --- | --- |
| 1 | GND | GND | Shared ground |
| 2 | VCC | VDD | Rated breakout supply |
| 3 | SCL | SCK | Q1 collector |
| 4 | SDA | SDA | Q2 collector |

Some boards swap the two power pins or use solder jumpers to select their polarity. The PCB color and the marking on a single regulator cannot establish a module's input rating.

## Build the two stages

![Functional wiring for two BC547B open-collector stages](wiring.svg)

| From | Through | To |
| --- | --- | --- |
| TX1, GPIO line 0 | R1, 10 kΩ | Q1 base |
| RX1, GPIO line 1 | R2, 10 kΩ | Q2 base |
| Q1 collector | Short wire | OLED clock, SCL or SCK |
| Q2 collector | Short wire | OLED data, SDA |
| Both emitters | Common return | Modem GND, OLED GND and supply negative |
| Regulated 3.3 V positive | Short insulated wire | VCC or VDD of a compatible breakout |

Each NPN pulls its collector low when its base is driven high. When released, the OLED module's pull-up raises that line. The code already inverts both signals. Do not bypass the transistors, omit a base resistor, tie the GPIOs to the module supply or attach another bus device. A different level shifter may require a different driver.

The module must have working pull-ups to a compatible logic rail. Check the [SSD1306 interface description](https://cdn-shop.adafruit.com/datasheets/SSD1306.pdf#page=19) and the [BC547 family datasheet](https://www.onsemi.com/pdf/datasheet/bc550-d.pdf). The block diagram shows electrical roles. The leg order depends on the part and viewing direction.

## Reusing earphone wire

Fine, flexible copper conductors from an old earphone cable can save space inside the case. Use insulated conductors for the short **TX1 and RX1 leads to the 10 kΩ resistors** and the **collector leads to SCL/SCK and SDA**. Keep both BC547B stages and both resistors in the circuit.

For **VCC/VDD and GND**, use thicker insulated copper wire. You can salvage the power conductors from a spare USB cable with both connectors removed. Keep the OLED on its regulated 3.3 V supply. Do not connect it to USB 5 V.

1. **Prepare the ends.** Disconnect all power and work on loose wires. Try tinning a spare end first. If the strands are enamel-coated, clear the coating only at the tips and check that solder wets the copper. Skip frayed wire and foil wrapped around thread. See [JLCPCB's guide to identifying and tinning headphone wire](https://jlcpcb.com/blog/how-to-fix-headphone-wire).
2. **Test before soldering to the board.** With each wire disconnected at both ends, check for low, steady resistance end to end while gently flexing it. Check between separate conductors for an open circuit (`OL` or no beep). Replace any lead that fails either check.
3. **Protect the joints.** Insulate each exposed joint and secure the wire so a tug cannot lift a solder pad. Route it away from sharp shield edges and the case seam.

## Power and packaging

The early prototype's resistor divider measured about 3.44 V without the full display load and fell to 2.6 V during a test. A later build used a local rail measured around 4.0–4.2 V. **Do not copy that connection from the prototype.** Its compatibility with every module and its role in the later shutdown are unverified. Use the regulated 3.3 V arrangement above with a breakout explicitly rated for it. Avoid backfeeding any modem rail.

1. With all supplies disconnected, check the wiring against the table. Inspect the solder joints, emitter connections and polarity. Resolve any persistent supply short before applying power.
2. Use a current-limited supply for initial evaluation. Keep the circuit on an insulated, ventilated bench with the antenna fitted. If probing live pins might bridge contacts, stop and use insulated test clips.
3. Run the [short display test](install.md). A successful command only means data was sent. Verify the visible result.
4. Before closing the case, check for pinched leads, exposed joints, pressure on the OLED glass and displaced thermal pads. Keep the antenna clear. Leave air space around the device on a firm surface.

**Thermal history.** The compact prototype displayed internal modem readings around 77–80 °C. USB disconnected unexpectedly and later reappeared. There is no confirmed cause. The reference device tree used an 85 °C `hot` trip for the modem zone. The [Linux thermal framework](https://docs.kernel.org/driver-api/thermal/sysfs-api.html) distinguishes this from a critical shutdown event. Never use that number as a safe operating target.

If the device gets unusually hot, smells burnt, or cuts out, disconnect power at the source if safe. Leave it off for inspection. Do not keep cycling power or change the thermal limits. External airflow can help a sound build. It cannot correct a short or an unverified power rail.
