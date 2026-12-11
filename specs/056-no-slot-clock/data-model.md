# Data Model: No-Slot Clock

## NoSlotClock

| Field | Type | Notes |
|---|---|---|
| mode | Locked, Unlocked | Locked until the 64-bit pattern matches |
| bitIndex | 0-63 | Position in the pattern (Locked) or in the 64-bit register read or write (Unlocked) |
| readBuffer | 8 bytes | Registers captured from the time source when the unlock completes |
| writeBuffer | 8 bytes | Bits written while Unlocked; a full 64 bits sets the offset |
| offsetSeconds | int64 | Written time minus host time; zero at power-on |
| resetDisable | bool | Register 4 bit 4 from the last write; when set, a reset doesn't abandon an unlock |

State transitions:

- Locked + read (A2=1): bitIndex returns to 0.
- Locked + write bit matching the pattern: bitIndex advances; at 64, capture registers, enter Unlocked with bitIndex 0.
- Locked + write bit not matching: bitIndex returns to 0.
- Unlocked + read: return the next register bit; after 64, enter Locked.
- Unlocked + write: store the next bit; after 64, compute offsetSeconds, enter Locked.
- Reset: if not resetDisable, enter Locked with bitIndex 0.
- Power cycle: enter Locked, bitIndex 0, offsetSeconds 0, resetDisable false.

Register layout (BCD, bit 0 first):

| Index | Contents |
|---|---|
| 0 | Hundredths of a second |
| 1 | Seconds |
| 2 | Minutes |
| 3 | Hours (bit 7 clear: 24-hour mode) |
| 4 | Day of week 1-7 (bit 4: reset disable, bit 5: oscillator off) |
| 5 | Day of month |
| 6 | Month |
| 7 | Year 00-99 |

## HostTime

Year, month, day, dayOfWeek (1 = Sunday), hour, minute, second, hundredths. Supplied by `std::function<HostTime()>`.

## Setting

`MachineConfig::noSlotClock` (bool, default true), JSON key `noSlotClock`. Applies to machines that have the MMU device; ignored elsewhere.

## Driver file

`CASSONSC.SYSTEM`, ProDOS type $FF (SYS), aux type $2000, in the volume directory ahead of `BASIC.SYSTEM`.
