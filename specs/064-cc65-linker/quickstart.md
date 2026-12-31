# Quickstart: checking the cc65 tools

Prerequisites: a Debug x64 build, and a cc65 tree with `bin` (the real
`ca65`, `ld65`, `cl65`, `ar65`, `od65`).

## One file

```powershell
x64\Debug\CassoCli.exe cl65 UnitTest\Fixtures\Ca65\hello.s -o hello.bin
```

Expected: the bytes 023 has for `hello.s`.

## Two steps

```powershell
x64\Debug\CassoCli.exe ca65 main.s -g
x64\Debug\CassoCli.exe ca65 util.s -g
x64\Debug\CassoCli.exe ld65 -C apple2-asm.cfg -o game.bin --dbgfile game.dbg -m game.map main.o util.o
```

Expected: `game.bin` equal to the real tools' output, and `game.dbg` loads
in the debugger with `SYM LOAD`.

## A library

```powershell
x64\Debug\CassoCli.exe ar65 a game.lib print.o sound.o
x64\Debug\CassoCli.exe ar65 tv game.lib
```

Expected: `game.lib` equal to the one the real `ar65` writes.

## The contents of an object file

```powershell
x64\Debug\CassoCli.exe od65 --dump-exports print.o
```

Expected: the text that the real `od65` prints.

## Three-way comparison

```powershell
pwsh -File scripts\RunCc65Oracles.ps1 -Cc65Root <cc65 folder>
```

For each source set it builds with the real tools, with Casso's `ca65` and
the real `ld65`, with the real `ca65` and Casso's `ld65`, and with Casso's
tools alone. Expected: four equal outputs for every set, or the same
failure from all four.

## Unit tests

```powershell
pwsh -File scripts\RunTests.ps1 -Configuration Debug -Platform x64 -Filter "FullyQualifiedName~Ca65|FullyQualifiedName~Cc65|FullyQualifiedName~Ld65|FullyQualifiedName~Cl65|FullyQualifiedName~CommandLine"
```
