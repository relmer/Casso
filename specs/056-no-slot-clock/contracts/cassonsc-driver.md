# Contract: CASSONSC.SYSTEM

## Inputs

- Loaded by ProDOS 8 at $2000 as the first system file on the boot volume.
- ProDOS globals: MLI $BF00, DATETIME $BF06, DEVNUM $BF30, DATELO/DATEHI $BF90-$BF91, TIMELO/TIMEHI $BF92-$BF93, MACHID $BF98.

## Effects

- With a clock present on a //e or //c and no clock driver installed: DATETIME is a JMP to the resident routine in language card bank 1, and MACHID bit 0 is set.
- In every other case: ProDOS globals are left as they were.
- The screen, the keyboard strobe, and the speaker are not touched.
- The next system file after `CASSONSC.SYSTEM` in the boot volume directory runs at $2000. With none, the MLI QUIT call runs.

## Resident routine

- At most 125 bytes, relocatable by patching the absolute operands listed in the installer.
- May use $200-$207. Restores every other location it changes, including the INTCXROM switch.
- On return, DATELO/DATEHI and TIMELO/TIMEHI contain the clock's date and time in ProDOS format.
