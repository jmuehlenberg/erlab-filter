# erlab-filter

Firmware for a Guition **JC1060P470C_I_W_Y** display (ESP32-P4, 7" 1024×600 touch, Ethernet port on the back; sold by many AliExpress shops under the same name, e.g. [this listing](https://de.aliexpress.com/item/1005010023056143.html)). The display shows the live status of an **Erlab Captair 483 Smart** filter hood and can change some of its settings.

The display talks to the hood over a direct LAN cable. It polls `http://192.168.0.200/status.xml` every 2 s.

## Features

- **Zustände (status):** three gauges (filtration, fan RPM vs. setpoint, face velocity), the 8 alarm indicators, operating time, the filter expiry date, and a running / off / alarm badge.
- **Historie (history):** the last 40 events of the hood.
- **Einstellungen (settings):**
  - fan setpoint, filter-saturation sensitivity, filter test timer and sound volume, each with a confirmation and read-back check
  - filter expiry date with remaining days
  - a "Filter gewechselt" button that resets the expiry to today + 2/3/4/5 years
- **Screen timeout:** the backlight is on while the hood runs or shows an alarm. It turns off 10 min after the hood is switched off or after the last touch. A touch wakes the screen.
- **Network:** tries DHCP first. With no DHCP answer (direct cable) it falls back to the static IP `192.168.0.201/24`.

## Which board?

Boards sold as JC1060P470C_I_W_Y look identical. They can still differ in two ways that matter for this firmware:

| | This firmware expects | If yours differs |
|---|---|---|
| ESP32-P4 chip revision | **v3.x**; built for rev ≥ 3.1 | A v1.x board does not boot this image. Rebuild with `CONFIG_ESP32P4_SELECTS_REV_LESS_V3=y`. |
| LCD panel | **"new" / V2 panel**; "V2" appears on the rear label | An old panel shows a white screen with a noise band. Use the old-panel init table from Guition's BSP (`JC1060P470C_I_W_Y_Old_Panel`) in `main/board.c`. |

Check the chip revision before flashing:

```sh
esptool --port /dev/cu.usbmodem101 chip-id    # prints "Chip is ESP32-P4 (revision v3.x)"
```

Back up the factory firmware first. A full backup lets you restore the original demo later:

```sh
esptool --port /dev/cu.usbmodem101 read-flash 0 ALL factory_backup.bin
```

## Build & flash

Requires ESP-IDF **v5.5.1 or newer**, because the board has an ESP32-P4 rev v3.x. It was developed with v5.5.6.

```sh
. ./env.sh                 # activates ESP-IDF v5.5 from ~/esp/esp-idf-v5.5 (Python 3.12)
idf.py build
idf.py -p /dev/cu.usbmodem101 flash monitor
```

Settings live in `idf.py menuconfig` → **Captair Display**:

- Captair IP address
- poll interval
- static IP and netmask
- DHCP timeout
- screen timeout
- default filter life
- settings user and password

## Hardware notes

- **Display:** JD9165 MIPI-DSI panel, "new/V2" init sequence, 2 lanes at 750 Mbps, 52 MHz pixel clock.
- **Touch:** GT911 on I2C (SDA 7, SCL 8, INT 21, RST 22).
- **Ethernet:** IP101 RMII PHY (MDC 31, MDIO 52, RST 51, 50 MHz ref clock in on GPIO 50).
- **Source:** all pins are in `main/board_config.h`. They come from Guition's schematic and BSP at <https://github.com/guitionofficial/P4-series>.
- **DSI clock:** on P4 rev 3.x the DSI PHY must use `MIPI_DSI_PHY_PLLREF_CLK_SRC_DEFAULT`. The legacy default aborts.

## Captair interface (as used here)

| Purpose | Request |
|---|---|
| Status | `GET /status.xml` |
| Fan setpoint | `GET /setting.htm?SPntMinSg=<1200..2800>&Validate=Update` |
| Sensitivity | `GET /setting.htm?Threshold=<1..5>&BgV=..&SRD=yyyy-mm-dd&Validate=Update` |
| Filter test timer | `GET /setting.htm?Seuil60H=<0, 30..250>[&enableTestFilter=enable60H]&Validate=Update` |
| Filter expiry | `GET /setting.htm?Filter=<type>&FRD=yyyy-mm-dd&Validate=Update` |
| Sound volume | `GET /status.htm?SoundVolume=<20..100>` |

`setting.htm` requires HTTP basic auth.

## Licenses

`main/fonts/Montserrat-Medium.ttf` is licensed under the SIL Open Font License 1.1. It is taken from the LVGL repository.
