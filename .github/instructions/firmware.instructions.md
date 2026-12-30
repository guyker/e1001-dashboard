---
applyTo: "src/firmware.cpp,src/app/**,src/hal/**,platformio.ini"
---

# E1001 firmware rules

## Hardware facts (from Seeed's E1001 documentation)

| Function | GPIO | Notes |
|---|---|---|
| Panel SPI SCK / MOSI | 7 / 9 | Shared with the microSD card |
| Panel CS / DC / RST / BUSY | 10 / 11 / 12 / 13 | UC8179 controller, GDEY075T7 panel |
| microSD CS / detect / power enable | 14 / 15 / 16 | Drive CS high when the card is unused |
| microSD MISO | 8 | |
| Buttons: refresh (green), right, left | 3 / 4 / 5 | Active low, use pull-ups |
| Status LED (green) | 6 | Active low |
| Buzzer | 45 | PWM (LEDC) |
| Battery voltage ADC / measurement enable | 1 / 21 | Voltage divider x2; GPIO21 high only while sampling |
| I2C SDA / SCL | 19 / 20 | SHT4x temperature and humidity sensor, PCF8563 RTC |
| Debug UART TX / RX | 43 / 44 | Through the USB-C serial bridge, 115200 baud |

Verify any pin not in this table against the [schematic](https://files.seeedstudio.com/wiki/reterminal_e10xx/res/202004307_reTerminal_E1001_V1_2_SCH_251120.pdf)
before using it, and add it here.

## Rules

- `Serial` is UART0 (`ARDUINO_USB_CDC_ON_BOOT=0` in `platformio.ini`); that is what the
  USB-C port shows on Windows. Do not switch it to USB CDC.
- Deselect the microSD card before using the panel; a floating CS can hold the shared
  bus and block refreshes.
- Always hibernate the panel after a refresh, and before deep sleep. A panel left powered
  fades and wastes battery.
- Use full refreshes by default. Partial refreshes are faster but leave ghosting; if one
  is used, force a full refresh periodically.
- Every wait must be bounded. A hung Wi-Fi connect, HTTP request, or panel BUSY must time
  out and still let the device show an error state and sleep.
- With deep sleep enabled, finish pending work and arm wake without waiting in a
  blocking loop. The awake fallback still checks the current dashboard's schedule.
- Never commit Wi-Fi credentials, API keys, or tokens. Keep them in an ignored local file
  and document the required keys instead.
- Pin library and platform versions in `platformio.ini`. Changing a version is a
  separate, deliberate change that rebuilds both environments.
