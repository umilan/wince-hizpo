# The head unit

## Hardware & identity

| | |
|---|---|
| Brand | HIZPO (same unit sold as Saiyeeka), 7" DVD/GPS head unit for Toyota RAV4 2006–2012 |
| Board | MTK WinCE build; info screen shows **HMI ZYC010 / MCU YC801** |
| CPU | ARM11 (as stated in the specs) |
| OS | Windows CE 6.0 (GetVersionEx reports build 0) |
| Screen | 800 × 480, touch |
| RAM | 143,120 KB total, ~92,000 KB free with the car app running |
| SD card | mounted as `\SDMMC` |
| Look | the GUI is very close to the VMS Touring X series |

## Starting my own programs

- The unit's settings have a **navigation program path**. It points to `\SDMMC\GOCE.exe`,
  and the **NAVI** button starts it with an empty command line.
- Our window must be **topmost**: the car UI is a full-screen window that otherwise stays on top.
- Starting `\Windows\explorer.exe` from our app opens the Windows shell **behind** the car UI,
  so it's not usable. CE Probe has its own file browser for that reason.

## Firmware

- Not a Roadrover unit, so Roadrover / EN-PRIMA firmware does **not** apply.
- out-club.ru has an `update.exe` for this family (download was blocked for a new account).
- We don't flash firmware: all changes are done from the SD card with our own apps.

See also [device-reference.md](device-reference.md): firmware version strings, BT MAC,
filesystem map and confidence tags.

## Conflicting notes

- `explorer.exe`: this file says starting it opens the shell *behind* the car UI;
  device-reference.md says it is not in ROM and fails. Verify on the unit (CE Probe → Files → `\Windows`).

## Still unknown (CE Probe's first run should answer these)

- [ ] OEM / platform strings, CPU name and clock
- [ ] Internal storage volumes (e.g. `\ResidentFlash`, `\NandFlash`?) and free space
- [ ] Name and location of the car's main program and its DLLs
- [ ] Where the UI images live: loose files (BMP/PNG) or inside the program as resources/packs
- [ ] How button positions are defined: dialog resources, config files (ini/xml), or hard-coded
- [ ] Which COM port talks to the MCU (YC801) and which to GPS; baud rates
- [ ] Video input (reversing camera / AV-in) driver names
- [ ] Do steering-wheel / panel keys reach normal Windows key messages, or only the car app?
- [ ] Bluetooth stack (the BT screen is a modding target)
