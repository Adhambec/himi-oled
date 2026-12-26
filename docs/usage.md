# Controls and troubleshooting

[Home](../README.md) · [Hardware](hardware.md) · [Installation](install.md)

## Controls

| Action | Result |
| --- | --- |
| Briefly tap the verified button when **+** appears | Advance to the next page |
| Leave a detail page idle for 20 seconds | Return to Home |
| `sudo systemctl kill --kill-whom=main -s USR1 himi-panel.service` | Advance without using the button |
| `sudo systemctl kill --kill-whom=main -s USR2 himi-panel.service` | Return to Home |
| `sudo systemctl kill --kill-whom=main -s RTMIN himi-panel.service` | Show Speed for 40 seconds without generating traffic |
| `sudo systemctl stop himi-panel.service` | Send the display-off command and release GPIOs |

If needed, restart with `sudo systemctl start himi-panel.service`. For a different clock use a systemd service override with `Environment=TZ=Asia/Tashkent` under `[Service]`, replacing the example with your zone. The default is the system time zone.

## Reading the numbers

- **Down and up** use decimal bits per second. The program samples byte counters on a physical default route, preferring IPv4 and the lowest route metric among supported interfaces. It considers `wlan0` and `wwan0` through `wwan7`. USB and tunnels are excluded. Policy routing and simultaneous uplinks may differ from the displayed choice.
- **Data usage** shows interface totals in decimal bytes. They can include local network traffic and reset after a reboot or interface change. They do not show your carrier's remaining allowance.
- **CPU load** uses changes in Linux CPU accounting. The CPU page shows the higher available CPU-zone temperature. Home and Modem use `modem-thermal`. Missing readings display as `--`. The program leaves thermal thresholds unchanged.
- **Memory** uses total minus available RAM. The storage figure is space available on the root filesystem.
- **Radio** fields come from NetworkManager and ModemManager when available. A connected state is not proof of working internet. Signal percentages are software-reported quality values.
- **Intervals** are typically 4 seconds for throughput on Home, 1 second on Speed, 2 seconds on CPU Load, 5 seconds for time and modem temperature and 15 seconds for radio data. Display writes skip unchanged regions.

## Optional mobile counters

The prototype's mobile driver sometimes returned zero for both `wwan0` byte counters. With `--meter`, the service prepares a runtime nftables table, `inet himi_oled_panel`. Two named counters count inbound and outbound IP bytes on `wwan0`. There are no drop, forwarding or NAT rules and no packet payloads are collected. The C reader uses the fallback only when both native byte counters are zero. An existing table is left untouched. A firewall reload can clear counters.

```sh
sudo nft list table inet himi_oled_panel
```

If you enabled this option and want to remove its counters immediately, stop the service and verify that the table belongs to this project and contains only its two counters and related rules. Then use `sudo nft delete table inet himi_oled_panel`. Leave unrelated tables alone. Reinstall without `--meter` to keep it disabled.

## Diagnostics

| Symptom | What to check |
| --- | --- |
| Device gets unusually hot or cuts out | Disconnect power if safe, let it cool and inspect insulation and the power circuit. The [prototype had a thermal incident](hardware.md). Do not repeat a load test. |
| `--check` refuses the device | Confirm the HMUF02 model, UART status, GPIO controller, permissions and whether another program owns the lines. |
| Command succeeds but OLED stays blank | Power down. Verify pin order, shared ground, collector and emitter orientation, both base resistors, display controller and address. The write-only interface cannot confirm a response. |
| OLED glitches or dims | Check the regulated supply under load, lead length and pull-ups. Never replace the supply with a resistor divider. |
| No **+** or no page change | Use the control signals. See [button setup](button.md). |
| Speed is zero or `--` | Wait for two samples. Check `ip route`, the selected interface and `ip -s link show wwan0`. The optional meter can help on a compatible driver. |
| Carrier or signal missing | Check the network managers. The display does not change network settings. |
| Unit skipped at start | Check `systemctl status himi-panel.service` and the local approval file. A mismatched board requires a fresh hardware inspection and setup. |

## Optional bench diagnostics

Stop the service first. The following commands **drive both GPIOs**. Use them only after passing preflight and assembling the two verified transistor stages.

| Command | Effect |
| --- | --- |
| `sudo ./build/himi-hello --brief-bc547` | Display HI for four seconds, then power down the screen |
| `sudo ./build/himi-hello --meter-bc547` | Display HI for 20 seconds during a supervised power check |
| `sudo ./build/himi-hello --off-bc547` | Send display off |
| `sudo python3 tools/check_bc547.py --bc547` | Step through expected collector levels in four-second intervals on little-endian ARM64 |

The probe prints **expected** SCL and SDA levels. It does not measure the collectors. A driven base pulls its collector low. A released base lets the module pull that signal high. Use insulated clips fitted with power off if physical measurements are needed.
