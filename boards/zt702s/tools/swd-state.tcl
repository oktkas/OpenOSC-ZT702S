# Reads and saves the chip's state over SWD with swd-readonly.cfg: memory reads only, no halt, reset or flash writes.
# Usage: openocd -f swd-readonly.cfg -c "set outdir <folder>" -f swd-state.tcl
# Each region is printed and saved as <name>.bin; a region the debugger may not read is reported, not fatal.
# Never read the flash (0x08000000-) or the system area (0x1FFFF7E0-, UID and user system data) here: with FAP = 1
# they read as 0xFFFFFFFF, and afterwards the CPU can no longer fetch from flash (lockup, IACCVIOL) until power is
# removed; a watchdog reset does not clear it, and on battery the reset releases PC14 and the meter switches off.
# Measured 2026-12-12 on one XE-702S (ST-Link V2 clone, MEM-AP reads). The FAP state is in FLASH_USD (0x4002201C).
proc region {name addr bytes} {
    global outdir
    echo "== $name [format 0x%08X $addr] ($bytes B)"
    if {[catch {
        set words [read_memory $addr 32 [expr {$bytes / 4}]]
        set line ""
        set i 0
        foreach w $words {
            if {$i % 4 == 0} { if {$line ne ""} { echo $line }; set line [format "%08X:" [expr {$addr + $i * 4}]] }
            append line [format " %08X" $w]
            incr i
        }
        echo $line
        dump_image "$outdir/$name.bin" $addr $bytes
    } err]} { echo "   not readable: $err" }
}
init
at32.dap info 0
region scb_cpuid         0xE000ED00 16
region dbgmcu_idcode     0xE0042000 8
region flash_registers   0x40022000 256
region crm_registers     0x40021000 64
region ram_handover      0x20037F00 256
shutdown
