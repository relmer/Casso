# Contract: `CassoCli ca65`

> `064-cc65-linker` replaces the output of this command with an object file, and
> moves `--start-addr`, `--dos-bin`, `--flat` and the disk options to `ld65` and
> `cl65`. See `docs/Assembler.md` for the current options.

```text
CassoCli ca65 <source> [flags]
CassoCli run --ca65 <source>
```

The options match ca65's. One option in each argument. A value
is attached to a short flag or is the next argument.

| Option | Meaning |
|---|---|
| `-o <file>` | Output file. The default is `<source>.bin` |
| `-D <name>[=<value>]` | Define a symbol |
| `-I <folder>`, `--include-dir` | Add a folder to search for included files |
| `--bin-include-dir <folder>` | Add a folder to search for `.incbin` files |
| `-l <file>`, `--listing` | Write a listing to the file |
| `-t <target>`, `--target` | `none`, `apple2` or `apple2enh` |
| `--cpu <cpu>` | `6502`, `65SC02` or `65C02` |
| `--feature <name>` | Turn on a feature |
| `-i`, `-U`, `--merge-scopes`, `--warnings-as-errors` | As in ca65 |
| `-v`, `-h`, `-V` | Verbose, help, version |
| `--start-addr <address>` | Load address for source with no `.org`. The default is `$0803`. From ld65 |
| `--dos-bin`, `--flat`, `--disk` and the other disk options | As for the other dialects |

The other ca65 options are accepted with no effect, except `--create-dep` and
`--create-full-dep`, which are unknown options.

Exit status, the disk output flags and the diagnostic format match `merlin`.

An unsupported construct is reported as `DiagnosticKind::SubsetBoundary`. All of them
are reported in one run, together with any errors in the source.
