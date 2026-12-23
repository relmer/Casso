# File format contract

| File | Format | Direction |
|---|---|---|
| `.o` | cc65 object, version `0x0011` | written by `ca65`, read by `ld65` and `cl65` |
| `.lib` | cc65 library, version `0x000D` | written by `ar65`, read by `ar65`, `ld65` and `cl65` |
| `.cfg` | ld65 configuration | read |
| program | `bin` | written |
| `.map` | ld65 map file | written |
| `.lbl` | VICE label file | written |
| `.dbg` | cc65 debug info, version 2 | written through `DebugFileWriter` |

Checks:

- Casso's object, linked by the real `ld65`, links to the real bytes.
- The real object, linked by Casso's `ld65`, links to the real bytes.
- `od65 --dump-all` on Casso's object prints the same tables as on the real
  one, apart from times and the string pool order.
