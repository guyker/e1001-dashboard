# Flash the reTerminal E1001 from Windows

This bundle replaces the stock software on the **Seeed reTerminal E1001
monochrome** (ESP32-S3 with 32 MB flash). Do not use it on an E1002 or another
model. The flashing computer does not need the project, VS Code, or PlatformIO.

1. Extract the ZIP. In PowerShell, change to the extracted directory and
   install Espressif's flashing tool with Python 3:

   ```powershell
   py -3 -m pip install esptool==5.3.0
   $expected = (Get-Content .\SHA256.txt).Split()[0]
   if ((Get-FileHash .\e1001-dashboard.bin -Algorithm SHA256).Hash -ne $expected) {
       throw 'The firmware checksum does not match. Do not flash this file.'
   }
   ```

2. Connect the E1001 with a USB-C **data cable**, switch it on, and look under
   **Ports (COM & LPT)** in Device Manager. Replace `COM7` below with the E1001's
   port. Close any serial monitor or browser tab using it. If no port appears,
   see the [Seeed driver instructions](https://wiki.seeedstudio.com/getting_started_with_reterminal_e1001/#preliminary).
   If the stock firmware is asleep, press the green wake button and retry.

3. Check that the device reports ESP32-S3 and 32 MB flash. Before replacing the
   firmware, make a backup if you need to restore the current software and
   settings. The backup can contain your Wi-Fi credentials; keep it private.

   ```powershell
   py -3 -m esptool --chip esp32s3 --port COM7 flash-id
   py -3 -m esptool --chip esp32s3 --port COM7 read-flash 0x0 32MB e1001-stock-backup.bin
   ```

4. Write the **merged** image at offset `0x0`. It contains the bootloader,
   partition table, OTA boot data, and application. Do not substitute the
   standalone `firmware.bin`, use `--force`, or run a separate full flash erase.
   The merged write replaces the stock partition table and can overwrite
   existing settings even without a separate erase.

   ```powershell
   py -3 -m esptool --chip esp32s3 --port COM7 --baud 115200 write-flash 0x0 e1001-dashboard.bin
   ```

5. After the reset, expect **Today at a glance** with three sample cards. If
   needed, power-cycle and watch boot output at **115200 baud**. A short panel
   flash during a full refresh is normal. If flashing fails, do not bypass chip
   or flash protections; use the [Seeed Firmware Hub](https://seeed-projects.github.io/OSHW-reTerminal-Series-E-D/)
   for the E1001 factory image.
