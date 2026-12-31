# The Casso debug channel

A running Casso can be driven by other programs: a script, an editor
extension, or your own tool. They connect to its **debug channel**, a named
pipe that carries the same debugger commands you type in the debugger window
or give to `CassoCli debug`, and gets back structured replies.

This page covers turning the channel on, reaching it from the command line,
and the protocol itself, which is everything a client needs. An AI agent
driving the channel through `CassoCli` should start with
[DebuggerForAgents.md](DebuggerForAgents.md).

## Opening the channel

Start Casso with `--debugger`, or choose **Debug > Debugger...** in a Casso
that is already running:

```
Casso.exe --debugger
```

Either way the debugger window opens beside the emulator and the channel opens
with it. The machine is **not** paused, so a client can attach to a program that
is already running and watch it without changing what it does.

The channel stays open until the debugger window is closed or Casso exits.
Closing the window sends `closing` to every client; reopening it opens the
channel again with the same breakpoints. Breakpoints a client sets also stay
armed when that client disconnects.

## From the command line

`CassoCli debug --list` shows every running Casso with a channel open:

```
pid     title       machine     disk1               disk2   other-disks
20044   my-game     Apple //e   C:\Disks\game.woz   -       -
```

The columns are separated by tabs, so a title or a path containing spaces is
still one field. An empty drive, or an instance started without `--title`,
is `-`. `disk1` and `disk2` are the main Disk II card's drives, and
`other-disks` lists a second card's disks, as in `S5,D1 C:\Disks\data.dsk`.

`CassoCli debug --attach <pid>` runs commands against that instance, with the
same options a batch run takes:

```
CassoCli debug --attach 20044 --command "bp FDED" --command g
```

```
>bp FDED
Breakpoint #0 set at $FDED
>g
Stopped: breakpoint at $FDED
```

- A run the script starts is waited for before the next line runs, so each
  line acts on a stopped machine.
- Every run carries the `--max-cycles` budget (default 100,000,000).
- A run that has not stopped after `--timeout` seconds (default 120) is
  paused, and the command exits with status 3. The machine is left paused where
  it got to rather than running on after the script has gone.
- `--json` prints the records exactly as they arrive, one per line.

Exit statuses match a batch run:

| Status | Meaning |
|---|---|
| 0 | every line ran |
| 1 | a command failed |
| 2 | the channel closed, or no instance with that process id has one open |
| 3 | a run stopped on its budget, or outlasted `--timeout` and was paused |

## Connecting

The pipe is `\\.\pipe\Casso.Debug.<pid>`, with the Casso process id in decimal.
Any number of clients may connect at once.

Only the Windows account that started Casso can connect, and connections from
other computers are rejected. The channel can read and write the machine's
memory, so no other account is let in.

To find instances yourself, list the entries of `\\.\pipe\` whose names start
with `Casso.Debug.`, connect to each, and send `hello`.

A minimal PowerShell client:

```powershell
$pipe = New-Object System.IO.Pipes.NamedPipeClientStream ('.', 'Casso.Debug.20044', 'InOut')
$pipe.Connect (5000)

$writer = New-Object System.IO.StreamWriter ($pipe)
$writer.AutoFlush = $true
$writer.NewLine   = "`n"
$reader = New-Object System.IO.StreamReader ($pipe)

$writer.WriteLine ('{"type":"hello","id":1,"protocol":1}')
$reader.ReadLine()
```

## Framing

- One UTF-8 JSON object per line, ending in LF. A CR before the LF is accepted
  and never sent.
- No record contains a raw newline; newlines inside strings are escaped.
- A request line may be at most 1 MiB. A longer one is answered with an `error`
  record and the connection stays open.
- Every record has a `type`. **Ignore fields you do not recognize.** New fields
  are added without changing the protocol version.

## Handshake

Send `hello` first. It is optional, but it tells you what you reached.

```json
{"type":"hello","id":1,"client":"my-tool","protocol":1}
```

```json
{"type":"hello","id":1,"protocol":1,"pid":20044,"title":"my-game",
 "machine":"Apple //e",
 "disks":[{"slot":6,"drive":1,"path":"C:\\Disks\\game.woz"},{"slot":6,"drive":2,"path":null}],
 "mode":"applewin","state":"running"}
```

`state` is `running` or `paused`. `disks` lists every Disk II card's drives by
`slot` and `drive`, the main card's first; an empty drive's `path` is `null`.
Casso always answers with its own `protocol`; if yours is newer, decide for
yourself whether to go on.

## Requests

```json
{"type":"command","id":7,"line":"bp 0300"}
{"type":"command","id":8,"line":"300.30F","mode":"monitor"}
{"type":"command","id":9,"line":"g","budget":5000000}
{"type":"pause","id":10}
{"type":"mcpCall","id":11,"tool":"read_memory","arguments":{"address":"300","length":32}}
```

| Field | Required | Meaning |
|---|---|---|
| `type` | yes | `hello`, `command`, `pause` or `mcpCall` |
| `id` | yes | an integer you choose, echoed in the reply; unique on your connection |
| `line` | for `command` | one command line, exactly as you would type it |
| `mode` | no | `applewin` or `monitor`, for this line only. Other clients keep the mode they have |
| `budget` | no | the cycle budget for a run this line starts, for this line only. Without it a run is unbounded unless a `BUDGET` command set one. Someone may be using the machine, so set a budget only for runs nobody is watching |
| `log` | no | `false` omits this line from the console's log of an MCP client's calls, for a status poll |
| `tool` | for `mcpCall` | the MCP tool called |
| `arguments` | no | the tool's arguments as the MCP client sent them, an object |

Commands from every client run one at a time, in the order Casso receives
them. A reply goes only to the client that sent the request.

`pause` stops a running machine. Its reply comes at once, and the stop arrives
as a `stopped` notification.

`mcpCall` logs a tool call in the debugger's console, under the client's name
from its `hello`. Send one before the command lines the call runs. Those lines
and their output are logged under it. A call identical to the one before it,
lines and output included, is counted instead of logged again. Lines from a
client that doesn't send `mcpCall` aren't logged.

## Replies

```json
{"type":"reply","id":7,"status":"ok","command":"bp 0300",
 "data":{"kind":"breakpointSet","breakpoint":{"id":0,"kind":"address","address":768,"enabled":true}},
 "text":["Breakpoint #0 set at $0300"]}
```

| Field | Meaning |
|---|---|
| `status` | `ok`, `error`, `notAvailable` or `unknown` |
| `command` | the line as received |
| `data` | the typed result; `kind` says which fields it has. Absent unless `status` is `ok` |
| `text` | the lines the debugger window would print for this command |
| `error` | when `status` is not `ok`: `{"label":"...","detail":"..."}` |
| `usage` | when the arguments were wrong: the command's syntax line |
| `suggestion` | when the word is not a command of the mode: the line to run instead, this mode's equivalent or the closest command, with the arguments typed |
| `running` | `true` when the command left a run going. Absent otherwise |

**All numbers are JSON integers.** Addresses and bytes are never hex strings,
so format them however your client prefers.

### Runs

Run commands (`g`, `p`, `t`, and the Monitor's `G`, `S` and `T`) reply as soon
as the run starts. When the reply carries `"running":true`, a `stopped`
notification with `causeId` equal to your request's `id` is still to come. When
it does not, the run already finished and its `stopped` notification has
already arrived.

### Data kinds

| kind | Fields |
|---|---|
| `registers` | `a`, `x`, `y`, `p`, `s`, `pc`, and `flags` with `n`, `v`, `b`, `d`, `i`, `z`, `c` as booleans. On an Apple ///, `machine` has the environment, bank, and zero page registers as `E`, `B` and `Z` |
| `memory` | `rows`: `{address, bytes, region}`, where `region` is `mainRam`, `auxRam`, `lcBank1`, `lcBank2`, `rom`, `slotRom` or `io`, and on an Apple /// also `systemBank` or `bank0` to `bankE`. An I/O byte that cannot be read without side effects is `null` |
| `disassembly` | `lines`: `{address, bytes, mnemonic, operand, operandAddress, operandSymbol, target, label, documented}`. `operand` is always numeric; `operandSymbol` is the name of `operandAddress` and `label` the name of `address`, each `null` when none is loaded. On an Apple ///, the line at the stop also has `comment` when its access is through an extended address: `-> BANK0:289C` is the bank and address of the byte. A listing of one bank, such as `U BANK2:3000`, also has `space`, the bank's word. |
| `breakpointSet`, `breakpointList` | `breakpoint` or `breakpoints`: `{id, kind, address, last, at, opcode, condition, access, mode, disk, resolved, line, variable, enabled, hits}`, with absent fields left out. `at` is the address as text when it is in one bank, such as `BANK2:3000`. Kind `disk` has a `disk` object, the breakpoint's definition (see "Disk breakpoints" below), and an RWTS or driver breakpoint has `resolved`, the routine it stops at now, absent while its vector has no target. Kind `basicLine` has `line`, kind `basicVariable` has `variable` as it was typed, and kind `basicError` has neither. Kind `registerChange` has `register`: `{name, bit, value}`, where `name` is `E`, `B` or `Z` and `bit` and `value` are left out when the breakpoint stops on any change. A `breakpointList` with a `BPV` break armed has `videoBreak`: `{first, last}`, its scanlines. One with a `BPBEAM` break armed has `beamBreak`: `{scanline, cycle}` |
| `watchList`, `zeroPageList`, `bookmarkList` | `entries`: `{id, address, enabled, value}`, and for a BASIC watch `basic`, the variable, and `basicValue`, the text `PRINT` writes, a string in quotes, or null outside a running program |
| `searchHits` | `addresses`, and `regions`, the region each hit was read from |
| `stack` | `sp`, and `entries`: `{address, value}` |
| `softSwitches` | `switches`: `{name, value}` |
| `symbols` | `symbols`: `{name, address, table, constant, size}`, `size` being the bytes the symbol spans where its file stated it, else 0 |
| `cycles` | `count` |
| `mode` | `mode` |
| `fileIo` | `path`, `requested`, `transferred`, `address`, the first address loaded or saved, `isLoad`, `mismatch`, and `companion` when a debug or symbol file beside it was loaded too. A save adds `regions`: `{first, last, region}` for each run of addresses read from one region |
| `basicVariables` | `variables`: `{name, type, address, value}`, and `arrays`: `{name, type, address, sizes, values}`, where `type` is `real`, `integer` or `string`, each value is the text `PRINT` writes, `sizes` has each subscript's count, first subscript first, and `values` runs the first subscript fastest |
| `basicStack` | `frames`, newest first: `{kind, address, line}`, `kind` being `gosub` or `for`, and a `for` frame's `variable`, `limit` and `step` as `PRINT` writes them |
| `project` | `scope` (`debugFile`, `binary`, `machineBoot` or `machine`), `key`, `label`, `file` and `isAutomatic`, false for a project saved in a file of the user's choosing |
| `textScreen` | `columns`, 40 or 80, and `rows`, the text screen's rows as displayed, trailing spaces trimmed |
| `screenshot` | `path`, the PNG file the machine's picture was saved to, and its `width` and `height` |
| `message` | nothing beyond `text`, or `historyDiscarded`, `true` for a reset, an insert or an eject made in the past, which discards the history after that point. Absent otherwise |

More kinds may be added. For a kind you do not recognize, show `text`.

### The Z80

On a machine with a Z80 card, a reply about the Z80 has `"cpu":"z80"`: its
`registers` and `disassembly`, a breakpoint, a watch, a call stack and its
frames, a trace entry, and a `stopped` notification. With no `cpu`, it is the
6502's. The address fields are then the Z80's addresses.

The Z80's `registers` are `af`, `bc`, `de`, `hl`, `af'`, `bc'`, `de'`, `hl'`,
`ix`, `iy`, `sp`, `pc`, `i`, `r`, `im`, `iff1`, and `iff2`. An opcode breakpoint
for a Z80 opcode with a prefix has `prefix`. To run a line for the Z80, start it
with `Z80:`, as in `Z80:R`.

## Notifications

Notifications have no `id` and go to every connected client.

```json
{"type":"stopped","reason":"breakpoint","pc":768,"breakpointId":0,"causeId":9,"cycles":1834211,
 "registers":{"a":0,"x":1,"y":2,"p":48,"s":255,"pc":768}}
{"type":"resumed"}
{"type":"reset","kind":"soft"}
{"type":"machineChanged","machine":"Apple //c"}
{"type":"modeChanged","mode":"monitor"}
{"type":"log","text":"Breakpoint #3: A=$42 count=$07"}
{"type":"closing"}
```

| `stopped.reason` | What stopped the machine |
|---|---|
| `breakpoint`, `watchpoint` | a breakpoint or watchpoint fired. A `watchpoint` stop carries `watch` with the address, the access, and whether it stopped `after` the access or `before` the instruction that would make it |
| `step` | a step, step-over or step-out finished |
| `runTo` | the run-to address was reached |
| `budget` | the run's cycle budget ran out |
| `pause` | a `pause` request, or someone paused Casso itself |
| `brk`, `invalidOpcode` | a `BRK` or an invalid opcode, when those stops are on |
| `unstableOpcode` | the instruction at `pc`, not yet run, is an unstable undocumented opcode, with `BRKUNSTABLE ON`; `mnemonic` is its mnemonic, and there is no `breakpointId` |
| `disk` | a disk breakpoint (`BPDISK`) fired. `breakpointId` is the lowest id that matched, and `disk` is the report (below). `pc` is the next instruction, or for an RWTS or driver call the routine's first instruction, not yet run. When a breakpoint or watchpoint matches at the same stop, the reason is theirs and the stop has the `disk` object as well |
| `basicStep` | `BASICSTEP`, `BASICLINE` or `BASICOUT` ended; `basic` has the line |
| `basicError` | a BASIC error, with `BRKBASIC ON`; `breakpointId` is its entry, and `basic` has the error's `code`, its message and the line |

- A BASIC stop, a `basicLine` or `basicVariable` breakpoint's among
  them, has `basic`: `line`, `null` in direct mode; for a variable, its
  `variable`, `changeLine` (the line of the statement that changed it),
  `previous` and `value`; for an error, `code`, `error` (the message, as
  `DIVISION BY ZERO`) and `handled`, true while `ONERR` is on.
- `causeId` is present only when a command's run ended. A breakpoint hit while
  the machine was simply running, or a pause from the Casso window, carries
  none.
- `machineChanged` means every breakpoint and watchpoint was cleared, since
  their addresses belonged to the old machine. `reset` keeps them.
- `log` is a message a logging breakpoint (`BPLOG`) wrote at a hit, as the
  console has it. Log notifications go only to a client whose `hello` set
  `"logs":true`, since a breakpoint in a tight loop writes thousands a
  second. Don't set it in a client that reads the pipe only between sending
  a request and reading its reply. Each pump sends at most 256, then one log
  notification with the count of the rest.
- `closing` is the last record before the pipe closes.
### Disk breakpoints

A disk breakpoint's `disk` object in `breakpointSet` and `breakpointList` is
what `BPDISK` was given; a filter left out matches any and is omitted.

| Field | Meaning |
|---|---|
| `event` | `sectorRead`, `addressField`, `head`, `writeMode`, `writePrologue`, `writeBlocked`, `dosSector`, `proDosBlock`, `rwtsCall`, `driverCall`, `motor`, `driveSelect`, `inserted`, `ejected` |
| `slot` | the slot given, 1 to 7: the breakpoint is for that slot's Disk II card alone |
| `drive` | 1 or 2: the drive of the card in `slot`, or without a `slot` the main card's |
| `track`, `sector`, `volume`, `block` | the numbers given |
| `head`, `quarterTracks` | head and write-mode positions: `any`, `range`, `wholeTracks` or `half`, and `[first, last]` for a range |
| `motor` | `any`, `on`, `off` or `stopped` |
| `command` | the RWTS or driver command, as its number |
| `options` | `passed`, `badChecksum`, `wrongTrack`, `bump`, `every` |
| `addressMarks`, `dataMarks`, `format` | custom marks, each nibble a number or `null` for `??`, and 13 or 16 with custom address marks |
| `unresolved` | `true` while an RWTS or driver breakpoint's vector has no target |

A stop's `breakpoint` object is the breakpoint or data breakpoint that stopped
the machine, with the fields in `breakpointSet`, as it was at the stop. A
temporary one is then removed. A stop made by `BPV`, `BPBEAM` or `FRAME` has a
`beam` object instead: `{kind, scanline, last, cycle}`, where `kind` is
`scanline`, `position` or `frame`.

A stop's `disk` object is the report. Fields that do not apply to the event
are omitted, and drives are numbered from 1.

| Field | Meaning |
|---|---|
| `event`, `slot`, `drive`, `quarterTrack`, `motorOn`, `instruction` | every stop: the instruction is the one responsible |
| `previousQuarterTrack`, `bump`, `phases` | head stops |
| `field` | field stops: `{format, track, sector, volume, storedChecksum, expectedChecksum, wrongTrack, storedDataChecksum, expectedDataChecksum, dataChecksumGood, addressInstruction, dataInstruction, passed}`, `wrongTrack` on an address field only, the data fields where a data field was read |
| `epilogue`, `epilogueRandom` | sector reads: the three nibbles after the data checksum, and whether the drive reads them at random |
| `logicalSector`, `block`, `physicalSectors`, `order` | DOS sector and block stops; `order` is `dos33` or `proDos` |
| `protected` | write stops |
| `request`, `vector` | RWTS stops: `{slot, drive, volume, track, sector, command, buffer}` from the IOB; driver stops: `{command, unit, buffer, block}`; and the vector the routine was found through |
| `motorEvent` | motor stops: `on`, `off` or `stopped` |
| `previousDrive` | drive-select stops |
| `image` | insert and eject stops: the image's file name |

New `event` values may be added; for one you do not recognize, display the
stop by its reason and `pc`.

## Errors outside a command

```json
{"type":"error","error":{"label":"malformed request","detail":"The line is not a JSON object."}}
```

Sent for a line that is not JSON, a record with no `type` or `id`, or a line
over 1 MiB. The connection stays open.

## Versioning

`protocol` goes up only when an existing field changes meaning or is removed.
New fields, data kinds, notifications and stop reasons do not change it.
