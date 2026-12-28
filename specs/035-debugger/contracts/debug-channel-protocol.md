# Contract: Debug Channel Protocol

**Version**: 1

This document is the whole contract for a client of a running Casso's debug
channel, and is written so that a client (the planned VS Code debug adapter)
can be built from it alone. The same records are what `CassoCli debug --json`
prints.

## Transport

- **Pipe name**: `\\.\pipe\Casso.Debug.<pid>`, where `<pid>` is the Casso
  process ID in decimal with no padding.
- **Duplex byte-mode named pipe.** Open it with `CreateFileW (name,
  GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr)`, or
  with any runtime's named-pipe client (Node: `net.connect ('\\\\.\\pipe\\Casso.Debug.1234')`).
- **Availability**: the pipe exists only while that instance's debugger is
  open (the debugger window, or a Casso started with `--debugger`). If the pipe
  does not exist, the debugger is closed.
- **Access**: only the user account that runs Casso can connect. Remote
  connections are rejected.
- **Clients**: any number may connect at once.
- **Discovery**: enumerate the entries of `\\.\pipe\` whose names start with
  `Casso.Debug.`, connect, and send `hello`. `CassoCli debug --list` does
  exactly this.

## Framing

- **UTF-8 JSON, one object per line**, terminated by LF (`\n`). CR before LF is
  tolerated on input and never sent.
- **No object contains a raw newline.** Newlines inside strings are escaped as
  `\n`.
- **Maximum line length is 1 MiB.** A longer line is rejected with an `error`
  record and the connection stays open.
- **Every record has a `type` field.** Clients MUST ignore fields they do not
  recognize, and servers MUST ignore unknown request fields, so fields can be
  added without a version bump.

## Handshake

The first record a client sends SHOULD be `hello`. A client MAY send commands
without it.

```json
{"type":"hello","id":1,"client":"vscode-casso","protocol":1}
```

```json
{"type":"hello","id":1,"protocol":1,"pid":1234,"title":"035-debugger",
 "machine":"Apple //e Enhanced",
 "disks":[{"slot":6,"drive":1,"path":"C:\\Disks\\game.woz"},{"slot":6,"drive":2,"path":null}],
 "mode":"applewin","state":"paused"}
```

`disks` MUST list each drive of every Disk II card by `slot` and `drive` (from
1), the main card's first. `path` is `null` for an empty drive.

If the client's `protocol` is higher than the server's, the server still
replies with its own `protocol`, and the client decides whether to continue.

## Requests

```json
{"type":"command","id":7,"line":"bp 0300"}
{"type":"command","id":8,"line":"300.30F","mode":"monitor"}
{"type":"command","id":9,"line":"g","budget":5000000}
```

| Field | Required | Meaning |
|---|---|---|
| `type` | yes | `hello`, `command`, `pause` |
| `id` | yes | client-chosen integer, echoed in the reply; unique per connection |
| `line` | for `command` | one command line, exactly as typed in the chosen mode |
| `mode` | no | `applewin` or `monitor` for this line only; default is the session's mode |
| `budget` | no | cycle budget for a run started by this line, a whole number from 1 to 2^53; anything else is a `malformed request`. Absent: the session's `BUDGET`, which is unbounded unless a client set one. A person may be using the machine, so a client should set a budget only for unattended runs |

- **Ordering**: commands from all clients run one at a time in the order the
  server receives them. A reply is sent only to the client that sent the
  request.
- **`pause`**: needs no `line`. It stops a running machine and produces a
  `stopped` notification with reason `pause`. Its reply is sent at once.

## Replies

```json
{"type":"reply","id":7,"status":"ok","command":"bp 0300",
 "data":{"kind":"breakpointSet","breakpoint":{"id":0,"kind":"address","address":768,"enabled":true}},
 "text":["Breakpoint #0 set at $0300"]}
```

| Field | Meaning |
|---|---|
| `status` | `ok`, `error`, `notAvailable`, `unknown` |
| `command` | the line as received |
| `data` | typed payload; `kind` identifies the shape (see below). Absent on `error` and `unknown` |
| `text` | array of lines, the same text the window and batch mode print in the line's mode |
| `error` | on non-`ok`: `{"label":"...","detail":"..."}`, the two-line error shape |
| `running` | `true` when the command left a run in progress, so a `stopped` notification with this `id` as `causeId` is still to come. Absent otherwise. Added during implementation so an unattended client (`debug --attach`) knows whether to wait |

**All numbers are JSON integers. Addresses and bytes are never hex strings.**
Clients format them.

- **Run commands** (`g`, `p`, `t` and the Monitor `G`/`S`/`T`) reply `ok` when
  the run starts. The outcome arrives as a `stopped` notification.
- **Commands still in progress**: a `stopped` notification caused by a command
  carries that command's `id` as `causeId`.

### Data kinds

| kind | Fields |
|---|---|
| `registers` | `a`, `x`, `y`, `p`, `s`, `pc`, `flags` (`{"n":bool,"v":…,"b":…,"d":…,"i":…,"z":…,"c":…}`) |
| `memory` | `rows`: `[{"address":int,"bytes":[int],"region":"mainRam"|"auxRam"|"lcBank1"|"lcBank2"|"rom"|"slotRom"|"io"}]`; an unreadable I/O byte is `null` |
| `disassembly` | `lines`: `[{"address":int,"bytes":[int],"mnemonic":str,"operand":str,"operandAddress":int|null,"operandSymbol":str|null,"target":int|null,"label":str|null,"documented":bool}]`. `operand` is always numeric; `operandSymbol` names `operandAddress` when a symbol is loaded, and `label` names `address` (or the data block the line starts). |
| `breakpointSet`, `breakpointList` | `breakpoint` / `breakpoints`: `{"id","kind","address","last","opcode","condition","access","mode","enabled","hits","disk","resolved"}` (absent fields omitted). `mode` is `after` or `before` on a memory watchpoint. Kind `disk` (`BPDISK`) has a `disk` object, the breakpoint's definition (below), and, for an RWTS or driver call, `resolved`: the routine it stops at now, absent while its vector has no target |
| `watchList`, `zeroPageList`, `bookmarkList` | `entries`: `[{"id","address","enabled","value"}]` |
| `searchHits` | `addresses`: `[int]`, `regions`: `[string]`, the region each hit was read from |
| `stack` | `sp`, `entries`: `[{"address":int,"value":int}]` |
| `softSwitches` | `switches`: `[{"name":str,"value":bool}]` |
| `symbols` | `symbols`: `[{"name","address","table","constant"}]`, where `constant` is true for an equate, a value that is not an address |
| `cycles` | `count` |
| `mode` | `mode` |
| `fileIo` | `path`, `requested`, `transferred`, `address`, `isLoad`: bool, `mismatch`: bool, and `companion` when a file beside it was loaded too. A save adds `regions`: `[{first, last, region}]` |
| `profile` | `on`: bool, `instructions`, `cycles` (penalties included), `opcodes`: `[{"mnemonic","mode","count","cycles"}]` with base cycles only, `penalties`: `{"pageCross","branchTaken","branchCross"}` in cycles, `addresses`: `[{"address","symbol","cycles"}]` with `symbol` null where none holds the address (filled by `PROFILE LIST ADDR`, the hottest twenty) |
| `callStack` | `mechanism`: `"RECORDED"`, `"WALK"` or `"HYBRID"`; `rows`, innermost first, each a frame `{"callSite","target","type":"JSR"|"BRK"|"IRQ"|"NMI","provenance":"recorded"|"guessed","stackLevel","verified":bool,"symbol":str|null,"note":str|null}` or a break `{"break":"txs"|"pulledReturn"|"endedByJump"|"returnMismatch"|"stackWrap"|"reset"|"trackingBegan"|"powerOn"|"historyBegan"|"trackingRestarted"|"diskBoot","pc","opcode","text"}`, where the `text` of a `historyBegan` break is `Calls before history starts at $xxxx are not available.` and that of a `trackingRestarted` break, where recording began again after a move through history that no rebuild replaced, is `Calls before $xxxx are not available.`; `lastReturn`: the last frame that returned with a note (past inline parameters), or `null` (`CALLS`) |
| `callStackMode` | `mechanism` (`CALLS MODE`) |
| `trace` | `on`: bool, `total`: entries retained, `first`: the index of the first of `entries`, 0 for the oldest retained, `next`: the index of the entry after the last of `entries`, or null when that is the newest, `entries`: `[{"cycles","pc","bytes","instruction","symbol","a","x","y","sp","p","interrupt","access"}]` oldest first, where `bytes` is the opcode and the two bytes after it, or empty for an interrupt itself, which has an entry ahead of its handler with `IRQ` or `NMI` as its `instruction`, `symbol` is null where no symbol is at `pc`, `interrupt` is `"irq"` or `"nmi"` on the first instruction of an interrupt's handler and null on every other, and `access` is `{"address","direction":"read"\|"write","data","symbol"}` or null for an instruction that made no data access (`HISTORY`); an entry history could not replay, or is replaying now, is `{"available":false,"rebuilding":bool}` |
| `message` | no fields beyond `text`, or `historyDiscarded`: `true` for a reset, an insert or an eject made in the past, which discards the history after that point. Absent otherwise |

New kinds may be added; a client that does not recognize a kind uses `text`.

## Notifications

Notifications have no `id` and are sent to every connected client.

```json
{"type":"stopped","reason":"breakpoint","pc":768,"breakpointId":0,"cycles":1834211,
 "registers":{"a":0,"x":1,"y":2,"p":48,"s":255,"pc":768}}
{"type":"stopped","reason":"watchpoint","pc":2051,"watch":{"id":1,"address":1024,"value":65,"previous":160,"access":"write","accessPc":2048,"mode":"after"}}
{"type":"stopped","reason":"disk","pc":47400,"breakpointId":3,"disk":{"event":"sectorRead","slot":6,"drive":1,"quarterTrack":68,"motorOn":true,"instruction":47397,"field":{"format":16,"track":17,"sector":0,"volume":254,"storedChecksum":239,"expectedChecksum":239,"storedDataChecksum":44,"expectedDataChecksum":44,"dataChecksumGood":true,"addressInstruction":47439,"dataInstruction":47329,"passed":false},"epilogue":[222,170,235],"epilogueRandom":false}}
{"type":"stopped","reason":"unstableOpcode","pc":768,"mnemonic":"SHX"}
{"type":"resumed"}
{"type":"reset","kind":"soft"}
{"type":"machineChanged","machine":"Apple //c"}
{"type":"modeChanged","mode":"monitor"}
{"type":"closing"}
```

| `stopped.reason` | Cause |
|---|---|
| `breakpoint`, `watchpoint` | a table entry fired. A `watchpoint` stop carries `watch`: `mode` says whether it stopped `after` the access or `before` the instruction that would make it; `value` is the byte read or written, and `previous` the byte a write replaced, absent where the address is served by a device or the mode is `before` |
| `step` | a step, step-over or step-out completed |
| `runTo` | the run-to address was reached |
| `budget` | the run's cycle budget was spent |
| `pause` | a `pause` request, or the user paused in Casso |
| `brk`, `invalidOpcode` | `BRK` / `BRKOP` stops |
| `unstableOpcode` | `BRKUNSTABLE` is on and the instruction at `pc`, not yet run, is an unstable undocumented opcode of an NMOS 6502: `ANE`, `LXA`, `SHA`, `SHX`, `SHY` or `TAS`. The stop has `mnemonic`, the opcode's mnemonic, and no `breakpointId`. When a breakpoint matches at the same instruction, the reason is that breakpoint's (spec FR-444) |
| `disk` | a disk breakpoint (`BPDISK`) fired. The stop has `breakpointId`, the lowest id that matched, and a `disk` object (below). `pc` is the next instruction for every event but an RWTS or driver call, where it is the routine's first instruction, not yet run. When a breakpoint or a watchpoint matches at the same stop, the reason is `breakpoint` or `watchpoint` and the stop includes the `disk` object as well (spec FR-153) |

A stop at an address a loaded debug file maps to a source line carries `source`: `{"file":"main.a65","line":12}`, the file as the debug file records it and the innermost line when macros nest.

### Disk breakpoints

A disk breakpoint's definition, the `disk` object of `breakpointSet` and
`breakpointList`, holds what `BPDISK` was given:

| Field | Meaning |
|---|---|
| `event` | `sectorRead`, `addressField`, `head`, `writeMode`, `writePrologue`, `writeBlocked`, `dosSector`, `proDosBlock`, `rwtsCall`, `driverCall`, `motor`, `driveSelect`, `inserted`, `ejected` |
| `slot` | the slot given, 1 to 7; absent when none was |
| `drive` | 1 or 2; absent for either |
| `track`, `sector`, `volume`, `block` | the numbers given; absent matches any |
| `quarterTracks` | `[first, last]` for a head or write-mode position given as a range |
| `head` | `any`, `range`, `wholeTracks` or `half` |
| `motor` | `any`, `on`, `off` or `stopped` |
| `command` | the RWTS or driver command given, as its number |
| `options` | the options given, as strings: `passed`, `badChecksum`, `wrongTrack`, `bump`, `every` |
| `addressMarks`, `dataMarks` | three entries each, a number or `null` for `??` |
| `format` | 13 or 16: the data-field length `SECTORS` gave, for custom address marks |
| `unresolved` | `true` while an RWTS or driver breakpoint's vector has no target |

A `drive` without a `slot` is the main Disk II card's. The definition has no
condition other than the breakpoint's `condition`: an RWTS or driver breakpoint's request
is part of the definition (spec FR-151).

A disk stop's `disk` object holds the report (spec FR-154). Fields that do not
apply to the event are absent.

| Field | Meaning |
|---|---|
| `event`, `drive` | as above |
| `slot` | the controller's slot |
| `quarterTrack` | the drive's head; a track is the quarter track over four |
| `previousQuarterTrack`, `bump`, `phases` | head stops; `phases` has bit n set while phase n is on |
| `motorOn` | whether the motor runs, its spindown included |
| `instruction` | the address of the instruction responsible |
| `field` | sector, address, DOS sector, block and write-prologue stops: `{"format","track","sector","volume","storedChecksum","expectedChecksum","wrongTrack","storedDataChecksum","expectedDataChecksum","dataChecksumGood","addressInstruction","dataInstruction","passed"}`; `wrongTrack` only on an address-field stop, whether the field's track differs from the head's; `storedDataChecksum`, `expectedDataChecksum`, `dataChecksumGood`, `dataInstruction` and `passed` only where a data field was read |
| `epilogue`, `epilogueRandom` | sector reads: the three nibbles after the data checksum as they lie on the track, and whether they lie where the drive reads at random |
| `logicalSector`, `block`, `physicalSectors`, `order` | DOS sector and block stops; `order` is `dos33` or `proDos` |
| `protected` | write stops: whether the disk is write-protected |
| `request` | RWTS stops: `{"slot","drive","volume","track","sector","command","buffer"}` from the IOB; driver stops: `{"command","unit","buffer","block"}` |
| `vector` | RWTS and driver stops: the vector the routine was found through ($03D9's operand, or the device vector) |
| `motorEvent` | motor stops: `on`, `off` or `stopped` |
| `previousDrive` | drive-select stops |
| `image` | insert and eject stops: the image's file name |

New `event` values may be added; a client that does not recognize one shows
the stop by its reason and `pc`.

The `disk` stop among the notifications above uses the addresses of DOS 3.3's
RWTS as research R-041 records them from the System Master: the checksum
nibble read at $B925 (47397, with `pc` at the `BPL` after it), the address
prologue found at $B94F (47439) and the data prologue at $B8E1 (47329). Its
data checksum values are illustrative; tests take theirs from the fixture
they build.

- **`closing`** is the last record before the server closes the pipe, because
  the debugger was closed or Casso is exiting. Breakpoints and pause state are
  unaffected.
- **`machineChanged`** means all breakpoints and watchpoints were cleared.
- **`reset`** keeps them.

## Errors outside a command

```json
{"type":"error","error":{"label":"malformed request","detail":"The line is not a JSON object."}}
```

Sent for unparsable lines, a missing `type` or `id`, or an oversize line. The
connection stays open.

## Example session

```text
> {"type":"hello","id":1,"protocol":1}
< {"type":"hello","id":1,"protocol":1,"pid":1234,...,"state":"running"}
> {"type":"command","id":2,"line":"bp 0300"}
< {"type":"reply","id":2,"status":"ok",...}
< {"type":"stopped","reason":"breakpoint","pc":768,"breakpointId":0,...}
> {"type":"command","id":3,"line":"r"}
< {"type":"reply","id":3,"status":"ok","data":{"kind":"registers",...},"text":["A=00 X=01 ..."]}
> {"type":"command","id":4,"line":"g"}
< {"type":"reply","id":4,"status":"ok",...}
< {"type":"resumed"}
```

## Versioning

`protocol` increases only when an existing field changes meaning or is
removed. Added fields, data kinds, notification types and stop reasons do not
change it.

## Applesoft stops and debug projects (User Stories 21 and 22)

- New stop reasons: `basicStep` (a BASIC step ended) and `basicError`; BASIC
  breakpoints stop with `breakpoint`, the entry's `kind` being `basicLine` or
  `basicVariable`, and `BRKBASIC ON`'s entry has kind `basicError`. Each
  Applesoft stop has a `basic` object: `line` (`null` in direct mode); for a
  variable, `variable`, `changeLine`, `previous` and `value`; for an error,
  `code`, `error` (the message) and `handled` (ONERR on).
- Breakpoint entries gain `line` (kind `basicLine`) and `variable` (kind
  `basicVariable`).
- New data kinds: `basicVariables` (`variables` and `arrays`, each value as
  PRINT writes it) and `basicStack` (`frames`: `gosub` or `for`, its line,
  and a FOR frame's variable, limit and step).
- `breakpointSet` and `breakpointList` entries gain `name` (string, empty for
  the default).
- A `project` data kind (`levels`, `newItems`) is the reply to `PROJECT` and
  each of its forms. `levels` has an entry for each level in effect, the machine's
  first: `{"level","scope","key","label","file","isAutomatic","items"}`.
  `level` and `newItems` are `machine`, `disk` or `program`, and `items` is
  the count of the level's items. `scope` is `machine`,
  `disk`, `diskFile` or `hostFile`.
