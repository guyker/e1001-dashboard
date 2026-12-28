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

   To change only the settings later, rebuild the bundle and write just
   `0x1910000 e1001-config.bin`. If the bundle has no `e1001-config.bin`, it was
   built without `config/device.json` and the device shows **Device setup needed**.

5. After the reset, the first enabled dashboard appears, then redraws once it
   has connected to Wi-Fi, set its clock, and fetched data (up to about 40
   seconds). The top bar shows **Updated HH:MM** on success. If the device shows
   **Device setup needed**, the message names the configuration problem. If
   needed, power-cycle and watch boot output at **115200 baud**. A short panel
   flash during a full refresh is normal. If flashing fails, do not bypass chip
   or flash protections; use the [Seeed Firmware Hub](https://seeed-projects.github.io/OSHW-reTerminal-Series-E-D/)
   for the E1001 factory image.
