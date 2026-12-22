# Research: Memory Expansion Card

## R1. Registers

**Decision**: Low, middle, and high address at offsets 0 to 2 and data at offset 3. A data access advances the address. A bit 7 change from 1 to 0 in the low or middle byte increments the next byte up, on writes too.

**Source**: Apple II Technical Note, Memory Expansion Card #1; AE RamFactor manual, chapter 6.

The real card's counters ripple, so an advance is the same operation as a write of the incremented byte. One function sets a byte and increments the next one up when bit 7 falls, and both paths call it.

The 6502 reads before it writes in a read-modify-write instruction, and ROM 4 steps the address back with `DEC $C0C0`. The register has no side effect on a read, so this works without special handling.

## R2. Enable latch

**Decision**: The slot card's registers are disabled by a reset until an access to $Cn00-$CnFF. The //c's are always enabled.

**Source**: AE manual for the slot card. ROM 4 sizes the memory after a reset, and no $C4 page access is known to precede it.

## R3. Size detection

Software finds the size by writing a byte at the start of each 1 MB bank or by reading back. Reads past the end return $FF and writes there are lost. On a card of 1 MB or less, the high byte's top four bits aren't stored and read as 1s, so all sixteen values address the same megabyte.

## R4. Firmware and Apple's ROM

**Decision**: Write the slot card's firmware from the published entry points and call definitions, and build it with Casso's assembler for each slot. The //c uses the firmware in the user's ROM file.

**Alternative not taken**: Reusing `CassoBlock.s`. Its host registers take the same addresses as the card's registers, and software that drives the registers directly would fail.

## R5. When to format

The card has no battery, so its contents are random after a power cycle. The firmware reads block 2 on each first call and formats when it isn't a ProDOS volume directory of the right size. Screen holes alone aren't enough: a program that clears them would make the firmware format a card that has files.

Two marker bytes in the slot's screen holes skip the check on later calls.

## R6. Startup

ROM scans slots from 7 down and jumps to $Cn00 when $Cn01, $Cn03, and $Cn05 match a disk device. The card's ID bytes match, so its startup code runs. If block 0 isn't a boot block, the scan continues with the next slot. The original ][ and ][+ have no published flag for a PR#n. The zero page pointer at $00-$01 is $Cn00 only during the scan.

## R7. SmartPort extended calls

RamFactor and ROM 4 don't support them. The status byte doesn't advertise them.

## R8. The //c self-test keys

Checked 2026-12-21 on the ROMs Casso installs: ROM 4 on the //c and ROM 5 on the //c Plus. No fix was needed.

Both ROMs have the same test at $FAC8 in the reset code. It shifts closed apple ($C062) into a processor flag, then tests open apple ($C061):

| Keys down during the reset | Result |
|---|---|
| None, or closed apple only | An ordinary reset |
| Open apple only | A cold start |
| Both | The self-test, at $C7C1 |

So closed apple alone doesn't start the self-test on a //c, in Casso or on the real machine. In Casso, press Ctrl+Shift+R with both Alt keys down, or click the //c's Reset button with Ctrl and both Alt keys down.

`ScenarioTests/Apple2cSelfTestTests.cpp` resets each machine with both keys down. The self-test runs to "System OK" on both, with the expansion memory and without. The //c Plus's ROM clears only $0500-$05FF before the message, so the self-test's memory patterns are around it on the screen. ROM 4 clears the whole screen.
