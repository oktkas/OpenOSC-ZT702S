# ZT-702S boot: the factory bootloader and the fast power-on

Why the ZT-702S has to be held about two seconds to switch on, what its factory bootloader does, and the small boot stage
("stage 0") this port can hook into it so that a short press is enough. For the flash map and the pins see
[HARDWARE.md](HARDWARE.md); for using the setting see [README.md](README.md#added-in-this-port).

Where the facts come from, as in HARDWARE.md: *(from the stock firmware)* is static analysis of one XE-702S's factory
bootloader (the files `/openosc/BACKUP` holds, page 0 + 1 CRC32 364540fc, code CRC32 f7684ff7; disassembled 2026-12-12),
*(measured)* was seen on that device, *(not yet measured)* is the design's expectation. Times derived from the code are
estimates until measured. The hook is made for this one factory bootloader: the installer writes nothing unless the
factory code has the same CRC32.

- [The factory bootloader](#the-factory-bootloader)
- [Stage 0](#stage-0)
- [Installing](#installing)
- [SWD](#swd)
- [Recovery with a probe](#recovery-with-a-probe)

## The factory bootloader

### Layout *(from the stock firmware)*

| Address | Content |
| --- | --- |
| 0x08000000–0x0800031F | Vector table (reset vector 0x080C0049) and Keil's `__scatterload` with the compressed RW data |
| 0x08000320–0x08000FFF | Empty (0xFF): the rest of page 0 and all of page 1 (0x08000800–0x08000FFF) |
| 0x080C0000–0x080C9F00 | Code: Keil/ARMCC, the Artery BSP, FatFs, Artery's USB mass storage example |
| 0x080C9F5A, 0x080CAB12, 0x080CB936, 0x080CD13E | Four boot logos, one chosen by straps on PC1–PC3 |
| up to 0x080D129B | Fonts and messages |
| 0x080D129C–0x080D1FFF | Empty; the last page (0x080D1800) holds stage 0 once installed |

### What a start does *(from the stock firmware)*

Reset_Handler (0x080C0049) → SystemInit (0x080C0E50: FPU on, internal 8 MHz clock, VTOR = 0x08000000) → main (0x080C5B50):

1. EOPB0 (0x080C1DF4): if its low byte is not 0 (96 KiB of RAM), it writes 0 (224 KiB) and resets.
2. The hand-over words at 0x20037FD0 / 0x20037FD4 (through a pointer at 0x2000000C):
   - 0xA8C30052 / 0x760380DE, an application's request for the USB disk (this port's Recovery): rewritten to
     0x12345678 / 0xF1D4E6A8, then a reset (0x080C0F30, AIRCR).
   - 0x12345678 / 0xF1D4E6A8: USB disk mode, with PC14 high from the start.
   - 0x64864464 / 0xFED90BAC: cleared, then the application at once (0x080C0BB4).
3. Clocks, then the pins (0x080C1068): **PC14 low**, the power hold off.
4. The display and the logo.
5. **Two delays of 500 ms**, then **PC14 high** and the backlight on.
6. F1 (PA5, low = held) read three times, 500 ms apart: held = USB disk mode.
7. The application check (0x080C6768): its initial stack pointer neither 0 nor 0xFFFFFFFF and in RAM (top byte 0x20).
   No application: a message and USB disk mode.
8. The hand-over 0x64864464 / 0xFED90BAC written and **a reset** (0x080C0B94); after it step 2 starts the application
   (MSP and PC from 0x08001000).

### Why the power key has to be held

PC14 holds the supply on. Until step 5 the bootloader keeps it low, so the meter runs only while the key is held; the
reset in step 8 releases every pin, PC14 included, and the application sets it again only when it starts. The key has to
be held across all of it: about 1 s to step 5, the F1 window, the reset and the application's start, some 2.2 s *(from
the stock firmware; not yet measured)*. The first second looks like a guard against switching on by accident; the reset
before the jump is the Artery example's way of leaving the bootloader with all peripherals in their reset state.

### USB disk mode *(from the stock firmware)*

- The storage chip's JEDEC ID is checked; the FAT is mounted, or formatted (label `DISK`) when it does not mount. The
  folders `firmware` and `pic` are made when missing. USB mass storage, VID 0x2E3C, PID 0x5720.
- About 3.2 s after the computer's last write, while still in this mode, it looks in `firmware` for
  `ZOYI-702S-FW-V%d.ZTK`: a header with the length, a CRC16 and the key `ZX79AEDK`, data in a modified DES
  ([`scripts/bin_to_ztk.py`](../../scripts/bin_to_ztk.py)). It programs at most 256 pages of 2 KiB from 0x08001000
  (0x080C4364 ff.), checks the CRC16, deletes the file and tries up to three times.
- **F2** leaves the mode through a reset into the application.
- The hard fault handlers are endless loops.

## Stage 0

### Why not in front of the factory bootloader

The obvious place, flash page 1 (empty) with page 0's reset vector pointing to it, cannot be written on a meter as sold.
With read protection on (FAP), the AT32F403A protects pages 0 and 1 (0x08000000-0x08000FFF) against erase and program
by itself ([reference manual](https://www.arterychip.com/download/RM/RM_AT32F403A_407_EN_V2.06.pdf), flash access
protection) *(vendor-doc; measured 2026-12-12: every write there failed, nothing changed)*. That attempt is kept on the
branch `power-on-page0`.

### A hook inside the factory bootloader

The factory code (0x080C0000 ff.) is in bank 2, which is not protected. Early in every start, after the EOPB0 check and
the hand-over words but before the logo and the delays, main calls the clock set-up (0x080C78DA), whose first instruction
is `bl 0x080C257C` (crm_reset) at **0x080C78DC**. The installer rewrites that 2 KiB page (0x080C7800-0x080C7FFF) with
this one instruction changed to `bl 0x080D197C`. Clearing bits of the instruction without an erase would have been
safer, but this flash refuses to program a byte already written *(measured 2026-12-12: a byte programmed 0xF0, then
0x30, failed)*. 0x080D197C is in the factory window's last page (0x080D1800-0x080D1FFF), empty in the factory layout,
and stage 0 lives there
([`bootloader/stage0.c`](bootloader/stage0.c), about 400 bytes; [`bootloader/stage0.h`](bootloader/stage0.h)).

Stage 0, called in place of crm_reset ([`bootloader/stage0_logic.h`](bootloader/stage0_logic.h)):

- If the power key is held, F1 is not, the factory is not in its USB disk mode (its counter at 0x20000010 below 200),
  an application is there and the setting is not "factory", it sets PC14 high and times the key against the
  **Power-on hold**. Held long enough, it starts the application itself, in the state the factory gives it (SystemInit's
  internal clock, VTOR 0x08000000, FPU on; SysTick, PA5 and the priority grouping as after reset). Released earlier (up
  for 20 ms: the carbon contact bounces), it sets PC14 low and the meter switches off.
- Otherwise it calls crm_reset and returns: the factory starts as it always did. That covers a start without the key
  (the application's reset, its watchdog, USB power coming), Recovery and F1 for the USB disk (held about 2 s as
  before).

The page:

| Address | Content |
| --- | --- |
| 0x080D1800 | Header: magic "O7S0", the entry |
| 0x080D197C | Code, from the entry |
| 0x080D1C00-0x080D1FFF | The hold: one word a record, `~ms << 16 \| ms`, appended; the last valid one counts |

A change of the hold appends a record. After 256 the page is written again with one record, which has the same risk
as installing: the hook calls into it.

**Expected, not yet measured:** PC14 high a few hundred microseconds after the key closes (the factory's start up to its
clock set-up runs first), then the application's own start time.

## Installing

Settings > Power > **Power-on hold** in OpenOSC: **Instant**, 0.1, 0.25, 0.5 or 1 s install stage 0 with that hold, or
change the hold; **Factory (2 s)** removes it ([`drivers/bootpatch.c`](drivers/bootpatch.c),
[`src/fast_power_on.cpp`](src/fast_power_on.cpp)). The choice is written at once. Nothing needs a probe or unprotecting
the chip.

1. The factory code 0x080C0000-0x080D17FF must have CRC32 0x39B51A22 (with the hook as it came), the hook site must hold
   the original BL and the last page must be empty. Otherwise: "Unknown bootloader: nothing written".
2. The battery must be measured at 3.5 V or more and not low. Otherwise: "Battery too low: nothing written".
3. Stage 0 and the first record are written into the last page and compared. A failure here changes nothing: no code
   calls the page yet.
4. The hook's page: copied to RAM, the instruction changed, the factory code's CRC checked on the copy, then erased,
   programmed and compared, from RAM with interrupts off, three attempts. **This is the one step that can leave the
   meter without a start**: a power loss between the erase and the end of programming, some tens of milliseconds
   *(not yet measured)*. Then only SWD helps ([Recovery](#recovery-with-a-probe)).

**Factory (2 s)** writes the hook's page back as it came (its CRC checked first) and erases stage 0's page: the flash is
again byte for byte the factory's. It has the same short risk as installing.

## SWD

The pads S (PA14, SWCLK), D (PA13, SWDIO), G and V are beside the battery holder (HARDWARE.md). The chip's read protection
(FAP) is on; what a debugger can still do was checked on 2026-12-12 with an ST-Link V2 clone (firmware V2J37S7) and
OpenOCD 0.12 *(measured, one device)*:

- Wiring: D → SWDIO, S → SWCLK, G → GND. **V left open**: it is the battery rail, not 3.3 V. Battery in, the meter on
  OpenOSC with USB power; the Wireless Module closed (when it is open, OpenOSC uses PA13/PA14 as its UART).
- [`tools/swd-readonly.cfg`](tools/swd-readonly.cfg) connects without reset, halt or flash driver;
  [`tools/swd-state.tcl`](tools/swd-state.tcl) reads and saves the core and debug IDs, the flash controller's registers
  (FAP and the sector protection through FLASH_USD and EPPS), the clock and reset registers and the hand-over words:
  `openocd -f swd-readonly.cfg -c "set outdir <folder>" -f swd-state.tcl` (from `tools/`).
- Read: DPIDR 0x2BA01477, CPUID 0x410FC241 (Cortex-M4 r0p1), chip ID 0x70050344; FLASH_USD 0x03FFFFFE (bit 1, FAP: set,
  if its layout is that of the STM32F1's FLASH_OBR, which the AT32 reference manual has yet to confirm); EPPS 0xFFFFFFFF
  (no sector write-protected); RAM at 0x20037F00 readable, so EOPB0 = 0.
- **A debugger connected stops the application.** The flash and the system area read 0xFFFFFFFF, and with a debugger
  attached the core cannot fetch from the flash either: it locks up (DHCSR S_LOCKUP, CFSR IACCVIOL, HFSR FORCED, VTOR 0).
  Its watchdog resets the chip, which does not help; on battery the meter switches off. Only removing all power ends it;
  nothing is erased. Seen after every session, also one that read only RAM and registers *(measured)*; the reference
  manual says the main flash is protected while the chip is in debug mode *(vendor-doc)*. So SWD shows the state of a
  stopped chip, not of the running application, and the application cannot write flash meanwhile: power the meter off
  and on, the probe idle, before installing.
- Putting 3.3 V from the probe on V (battery out, USB off) switches the meter on at once; OpenOSC then sees an empty cell
  on its divider and switches off.

**Never**, on a meter whose data are not backed up: `flash …`, `reset` or `halt` scripts that load a flash driver,
`unlock` / `mass_erase`, Artery ICP's Unprotect or Erase, any tool's "unsecure" dialog. Removing the read protection
erases the whole flash: the factory bootloader and this device's calibration.

## Recovery with a probe

*(not yet done; the steps are the documented ones, untested on this device)* If the hook's page is ever left half
written (a power loss while it is rewritten), the meter does not start and only SWD helps:

1. Unprotect the chip (this erases all of the flash).
2. Program the four files of `/openosc/BACKUP` at the addresses `FACTORY_702S.txt` names: the factory page 0 + 1, the
   factory code, the stock settings page, the calibration page. Then a firmware `.ZTK` through the
   factory USB disk.
3. Set the read protection again (FAP), so the meter is again in the state it was sold in.

The files are kept on the meter's own disk; copy the folder to a computer before installing. Without them, step 2 has
nothing to program and the calibration is lost.
