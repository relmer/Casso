# Contract: `CassoCli ca65`

```text
CassoCli ca65 <source> [flags]
CassoCli run --ca65 <source>
```

| Flag | Meaning |
|---|---|
| `-o <file>` | Output file. The default is `<source>.bin` |
| `-S <address>` | Load address for source with no `.org`. The default is `$0803` |
| `-I <folder>` | Look in this folder too for included files. Can be repeated |
| `-l` | Generate a listing beside the object |
| `-d <symbol>[=<value>]` | Define a symbol |
| `-v` | Assembly summary on stderr |
| `--image`, and the other disk output flags | As for the other dialects |

There is no processor flag. `--cpu` is an error that points to `.setcpu`.

Exit status, the disk output flags and the diagnostic format match `merlin`.

An unsupported construct is reported as `DiagnosticKind::SubsetBoundary`. All of them
are reported in one run, together with any errors in the source.
