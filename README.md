---
tags: [t5-cockpit, stc15, esp8266, firmware, iot]
created: 2026-12-23
status: draft
aliases: [T5 Cockpit repository README]
---

# T5 Cockpit

> Created: 2026-12-23 | Status: Draft, prepared for private repository
> Related: [[T5-Cockpit-BlackBoard]] · [[T5-Cockpit-BlackBoard-English]] · [[MOC - Engineering]]

Firmware for the AI-Thinker BlackBoard T5: an STC15L2K32S2 controls the board's peripherals while an ESP8266 serves a local Wi-Fi dashboard. The original board tracks and native UART jumpers are retained; the documented hardware addition is a capacitor in parallel with C1 on the ESP supply after the MOSFET.

The article and its images belong to the separate personal website, not this repository. Planned article URLs after site deployment: [English](https://ivanoliv.github.io/blog/en/blackboard-t5/) · [Português](https://ivanoliv.github.io/blog/blackboard-t5/).

## Contents

| Path | Purpose |
|---|---|
| `stc_fw.c` | Integrated STC firmware: peripherals, power control and UART link |
| `esp_fw/esp_fw.ino` | ESP8266 Arduino firmware: access point, HTTP server and dashboard |
| `esp_fw/t5_config.example.h` | Template for local Wi-Fi settings; requires editing before compilation |
| `esp_test/esp_test.ino` | Historical serial-only ESP test without Wi-Fi |
| `diagnostics/` | Historical STC mapping and power test sources |

Diagnostic programs may drive unknown pins or outputs. They are retained as investigation records, not safe drop-in firmware. Disconnect loads and review the circuit before testing. Older diagnostic comments may describe hypotheses, including UART2, that differ from the final integration.

## Final wiring and signals

| Function | STC signal | Behavior |
|---|---|---|
| Red / blue / green LEDs | P2.5 / P2.6 / P2.7 | Active-low in the integrated firmware |
| Relay / buzzer | P3.3 / P3.4 | Active-high |
| DHT11 | P3.5 | One-wire data |
| K1 / K2 | P1.4 / P1.3 | Active-low |
| ESP power enable | P5.4 | Active-low, software soft-start |
| ESP operational link | P3.6 RX / P3.7 TX | UART1 alternate mapping, 115200 baud, 8N1 |

Native jumpers: `WIFI_TX` ↔ `CON5` and `WIFI_RX` ↔ `CON7`. The STC ISP header is RGT: `R` is P3.0 RX, `G` is ground, and `T` is P3.1 TX. The physical numbers in the bench record are STC pins 13, 12 and 14 respectively. Remove the WIFI jumpers while programming the STC, as documented in the bench notes.

For ESP flashing, the recorded wiring is USB–TTL TX → WIFI_RX, RX → WIFI_TX, GND → WIFI_GND, and GPIO0 → GND when entering the bootloader. The exact individual WIFI contact positions must be checked on the board before connecting. Use compatible logic levels and common ground.

## Configure and build

1. Copy `esp_fw/t5_config.example.h` to `esp_fw/t5_config.h`.
2. Set a unique Wi-Fi password of at least eight characters and remove the `#error` line from the local file. `t5_config.h` is ignored by Git; do not commit it or generated firmware containing your credentials.
3. Install SDCC and the Arduino ESP8266 core. The bench configuration used an approximately 22.1184 MHz STC clock and an ESP8266 generic 4 MB profile.

Example commands on Windows PowerShell, from the repository root:

```powershell
sdcc -mmcs51 stc_fw.c
cmd /c "packihx stc_fw.ihx > stc_fw.hex"

$fqbn = 'esp8266:esp8266:generic:eesz=4M1M,baud=115200'
arduino-cli compile --fqbn $fqbn --output-dir '.\build\esp' '.\esp_fw'
```

Flash `stc_fw.hex` with the official STC-ISP using the documented RGT connections and the appropriate MCU/clock settings. For the ESP, the recorded manual-reset workflow used `esptool` with `--before no-reset --after no-reset`, flash mode `dout`, size `4MB`, and offset `0x0`. Replace the port below with the actual USB–TTL port:

```powershell
python -m esptool --port COM10 --baud 115200 --before no-reset --after no-reset `
  write-flash --flash-mode dout --flash-size 4MB 0x0 '.\build\esp\esp_fw.ino.bin'
```

Power-cycle during `Connecting` with GPIO0 grounded; after flashing, disconnect GPIO0 from GND and restart. For STC-ISP, power-cycle when the tool is waiting for the MCU. Check erase and EEPROM settings before programming.

## Security and verification

- The dashboard uses HTTP, and `/cmd` has no separate application authentication. Keep the device on a trusted local network; do not expose it directly to the internet or a shared network without adding access controls.
- Source configuration and built binaries can contain the access-point password. Never commit your local header or build artifacts; changing the password requires rebuilding and reflashing the ESP.
- The original bench notes report end-to-end operation. This publication copy removes the embedded bench password and requires a local configuration. Both firmwares compiled during preparation, with fictitious Wi-Fi settings for the ESP; neither was reflashed or revalidated on the physical board.
- The STC and ESP use ASCII lines such as `RELAY=1`, `STATUS?`, `TEMP=<value>` and `HUM=<value>` over UART. K1 toggles the relay and K2 toggles the red LED in the integrated firmware.