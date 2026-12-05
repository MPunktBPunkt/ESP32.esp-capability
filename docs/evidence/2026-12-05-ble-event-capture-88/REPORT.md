# BLE real-RF event — not executed

No CAP16 window was taken for this gate. The USB adapter is present, and this host cannot open it as an HCI radio, so there is no controlled BLE transmit window to compare with idle.

`.89` was not opened. `.88` was not flashed for this attempt and stayed on ESP32.esp-iq `0.3.4`. No `phy_force_rx_gain`, no AGC function, no write to `0x6001c02c`, no RAW capture, no new trigger.

## Adapter

The lab host hostname is `DebianCursor`. Nothing in sysfs is named `crl`.

| Item | What was read |
|------|----------------|
| Dongle | USB `0a12:0001`, product string `CSR8510 A10`, `bcdDevice` `8891`, bus 2 device 45 |
| Kernel name | `hci1` |
| Interface driver seen earlier on that node | `btusb` |
| Built-in radio, not used | USB `8087:0025` Intel Wireless-AC 9260, `hci0` |
| BlueZ package | `bluez 5.82-1.1` (`hcitool`, `btmgmt`, `bluetoothctl`, `btmon` are installed) |
| bluetoothd | not active (`systemctl is-active bluetooth` → `failed`) |
| HCI socket | `hciconfig` and a raw `AF_BLUETOOTH` socket both return `Address family not supported by protocol` |
| Privilege | `sudo -n` asks for a password. The user is not in group `bluetooth` |
| usbfs node | `/dev/bus/usb/002/045` is not present, so the dongle cannot be opened from this mount |

Bluetooth version, LE feature bits, and whether LE advertising or extended advertising is supported were not read. Those answers need an HCI features exchange. They stay UNKNOWN.

No advertising was started. TX start, duration, interval, and channel were not produced. Capture counts are 0 TX and 0 idle.

## Comparison with the Zigbee candidate

The Zigbee characterization in `docs/evidence/2026-12-05-zigbee-peak-characterization-88` is the only controlled series from this session.

| Property | BLE | Zigbee coordinator |
|----------|-----|--------------------|
| Controlled sender | CSR8510 A10 is attached. HCI could not be opened. No TX | SLZB-06, NIB channel 11, PAN 5706, broadcast accepts |
| CAP16 burst | not measured | 3/100 flood windows, 0/20 idle, lobe in −8…−6 MHz |
| PEAK | not measured | TPR 0.15 / FPR 0.05 at `min_rms` 15. Not a usable detector |
| POWER | not measured | Fires on idle and on flood |
| BAND ±2 MHz | not measured | Fires on idle. Misses the two stronger lobes |
| Baseband | not measured | Region −8…−6 MHz, peak not a stable −7.3 MHz tone |
| Reproducible | not measured | PARTIAL. Rare, same band, width near 1.1 MHz |
| PHY feature | not measured | Symbol-0 chip correlation does not beat a wrong code |
| Pretrigger | no | no |

PASS A–F for BLE are NOT_EXECUTED. This run does not show that the CAP16/PEAK path detects a known BLE signal.

## Historical note

Earlier campaigns recorded the advertising access address `0x8E89BED6` on CAP16. That record is not a result of this gate. This gate did not search a new payload for it.
