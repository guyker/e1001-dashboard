# Flash the reTerminal E1001 from Windows

This bundle replaces the stock software on the **Seeed reTerminal E1001
monochrome** (ESP32-S3 with 32 MB flash). Do not use it on an E1002 or another
model. The flashing computer does not need the project, VS Code, or PlatformIO.

**e1001-config.bin contains your Wi-Fi password.** Share the bundle only with
people who may know it, and delete old copies you no longer need.

1. Extract the ZIP. In PowerShell, change to the extracted directory and
   install Espressif's flashing tool with Python 3:

   ```powershell
   py -3 -m pip install esptool==5.3.0
   foreach ($line in Get-Content .\SHA256.txt) {
       $expected, $file = $line -split '\s+'
       if ((Get-FileHash ".\$file" -Algorithm SHA256).Hash -ne $expected) {
           throw "The checksum of $file does not match. Do not flash this bundle."
       }
   }
   ```

2. Connect the E1001 with a USB-C **data cable**, switch it on, and look under
   **Ports (COM & LPT)** in Device Manager. Close any serial monitor or browser
   tab using the E1001's port. If no port appears,
   see the [Seeed driver instructions](https://wiki.seeedstudio.com/getting_started_with_reterminal_e1001/#preliminary).
   If the stock firmware is asleep, press the green wake button and retry.

   ```powershell
   $port = Read-Host 'Enter the E1001 COM port shown in Device Manager'
   ```

3. Check that the device reports ESP32-S3 and 32 MB flash. Before replacing the
   firmware, make a backup if you need to restore the current software and
   settings. The backup can contain your Wi-Fi credentials; keep it private.

   ```powershell
   py -3 -m esptool --chip esp32s3 --port $port flash-id
   py -3 -m esptool --chip esp32s3 --port $port read-flash 0x0 32MB e1001-stock-backup.bin
   ```

4. Write the **merged** image at offset `0x0` and the configuration image at
   `0x1910000` (the `spiffs` data partition). The merged image contains the
   bootloader, partition table, OTA boot data, and application. Do not
   substitute the standalone `firmware.bin`, use `--force`, or run a separate
   full flash erase. The merged write replaces the stock partition table and
   can overwrite existing settings even without a separate erase.

   ```powershell
   py -3 -m esptool --chip esp32s3 --port $port --baud 115200 write-flash 0x0 e1001-dashboard.bin 0x1910000 e1001-config.bin
   ```

   To change only the settings, use the procedure below. If the bundle has no
   `e1001-config.bin`, use a previously installed compatible configuration or
   build and flash a valid one; do not include a missing file in the command.

5. After the reset, the last saved enabled dashboard (or the first enabled
   dashboard) appears. If an update is due, it fetches and redraws (up to about 40
   seconds). The top bar shows data age, such as **Updated <1m**, on success. If the device shows
   **Device setup needed**, the message names the configuration problem. If
   needed, power-cycle and watch boot output at **115200 baud**. A short panel
   flash during a full refresh is normal. If flashing fails, do not bypass chip
   or flash protections; use the [Seeed Firmware Hub](https://seeed-projects.github.io/OSHW-reTerminal-Series-E-D/)
   for the E1001 factory image.

## Repair or change configuration only

Use this when this firmware and its partition layout are already installed. On
the development computer, create or fix the ignored `config\device.json` using
`config\device.example.json` as a template. Validate it before rebuilding:

```powershell
.\tools\build.ps1 Config-Check
.\tools\build.ps1 Firmware
```

Extract the rebuilt bundle and verify its checksums as in step 1. On the
flashing computer, with the port selected as in step 2, write only:

```powershell
py -3 -m esptool --chip esp32s3 --port $port --baud 115200 write-flash 0x1910000 e1001-config.bin
```

This leaves the application intact but replaces all data in LittleFS, including
the dashboard cache, saved page, and alerts. Keep the previous known-good
configuration image private for rollback. After reset, verify the expected
dashboard appears. **Device startup failed** is different from a configuration error:
restart first, and use known-good firmware if it persists.

## Validate opt-in deep sleep

Keep a known-good configuration image with `"deep_sleep": false` for rollback.
Set `"deep_sleep": true` in the test configuration. Use a short daytime schedule
(for example, `"every_seconds": 120`) and `"idle_check_minutes": 2` before trying
buttons-only sleep. After flashing on the device computer:

- Leave Clock visible with `display_schedule` omitted. Verify an update at the next
  enabled data tick, no minute-by-minute redraw, and no automatic update in a disabled
  window. Then enable a shorter `display_schedule` and verify display-only ticks advance
  the time without rereading the sensor or connecting to Wi-Fi. Verify coincident ticks
  produce one redraw and only a data fetch, and display-only ticks stop in their quiet hours.
- With a valid clock and `retry_failed_fetches: true`, disconnect Weather from Wi-Fi in
  an enabled data window. Verify the first retry after five minutes, no retry in a disabled
  window, and no delay to the next regular data tick. Verify Refresh still works on demand.
- In separate sleep cycles, press Left, Right and Refresh once. Confirm a single
  action per wake and a full refresh when the screen changes. Hold a button,
  confirm no repeated wakes while held, then release and verify it sleeps again.
  Separately verify normal boot with the GPIO3 Refresh strap held.
- Switch pages rapidly; only the last page should start a due update after the
  three-second linger. Refresh during the linger should start it immediately.
  Leave Status visible across a sleep and wake; verify dashboard work is paused
  there, the Wi-Fi badge says `Off`, and a failed connection adds `!`.
- Trigger repeated failed Weather updates and confirm one entry for the repeated
  reason. Open Alerts and press Refresh; the unread count should clear without
  resolving the entry. Reboot to check persistence, then restore Wi-Fi and verify
  a successful Weather update resolves the fault.
- After successful NTP sync, turn off Wi-Fi and power-cycle. Confirm Clock shows
  the right time and the last saved page/data appear. With an invalid RTC and no
  Wi-Fi, allow one automatic recovery attempt to fail. Switch between Clock, Weather,
  Status, and Alerts and confirm no automatic attempt occurs before the same hourly
  deadline, including over sleep. Restore Wi-Fi before the next deadline and press
  Refresh on Status or a dashboard to verify immediate recovery.
- With the dashboard flash cache off, take a good Clock reading. Switch to Weather,
  let the device sleep, then switch back before the next Clock data tick. Verify
  the last good indoor reading is shown without a new sample. After a cold boot
  no reading should be restored with the flash cache off.
- With empty data and display schedules and a valid clock, verify an idle timer causes
  no fetch or redraw. Then try `idle_check_minutes: 0` and verify button-only wake.
- Open Status and press Refresh on battery and again with USB-C attached. Compare
  the shown voltage with a trusted measurement if available. Record both power
  conditions; the reading does not identify charging or estimate remaining charge.
- Measure current between wakes and during a full refresh on battery. Compare
  average current over the configured update cycle; standby current alone does
  not establish weeks of runtime.
