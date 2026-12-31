# Contract: Bank Register

| Access | With a RamWorks | Without |
|---|---|---|
| Write to $C071, $C073, $C075, $C077 | Selects the bank and starts the paddle timers | Starts the paddle timers |
| Write to any other address in $C070-$C07F | Starts the paddle timers | Starts the paddle timers |
| Read of $C070-$C07F | Starts the paddle timers | Starts the paddle timers |

The selected bank is used by these accesses:

| Switches | Addresses |
|---|---|
| RAMRD | reads of $0200-$BFFF, less what 80STORE controls |
| RAMWRT | writes to $0200-$BFFF, less what 80STORE controls |
| 80STORE and PAGE2 | $0400-$07FF |
| 80STORE, PAGE2, and HIRES | $2000-$3FFF |
| ALTZP | $0000-$01FF, and $D000-$FFFF while the language card's RAM is on |

The video always uses bank 0.
