# cc65 C fixture

The same bounce demo as `../LlvmMos/bounce.c`, built for the cc65 debug file
reader tests.

- `bounce.c`: the source.
- `bounce.bin`: the program with its AppleSingle header removed. It has no
  header, and its load address is $0803.
- `bounce.dbg`: the debug file cl65 wrote.

Build command, with cc65 2.19:

    cl65 -t apple2 -g -O

In the debug file from cc65 2.19, every C symbol has type 0, globals are
absent, and stack offsets are not per instruction. This fixture therefore
covers source lines and breakpoints only.
