# Roadmap (ZT-702S port)

## Now

- Power-on hold: switching the ZT-702S on with a short press, a stage 0 hooked into the factory bootloader, set and
  installed from Settings > Power ([boards/zt702s/BOOTLOADER.md](../boards/zt702s/BOOTLOADER.md)). Installing and a
  short-press start work on one XE-702S (2026-12-12). Still to check on the device: timing of PE2 and PC14, removing,
  F1 / Recovery / stock `.ZTK`.

## Ideas

- An open replacement of the factory bootloader's own code (USB disk, `.ZTK` install) at 0x080C0000, behind stage 0.
- A charging screen when USB power comes to a switched-off meter, instead of starting the application.
- A boot menu: keys held at power-on for USB disk, a safe start, restoring the factory bootloader.
- Installing all three parts of an OpenOSC image natively (plain image and CRC32), without the factory's DES and
  without `startup/loader.c`.
- Checking the application's CRC before the jump, and counting failed starts to fall back to the USB disk.
