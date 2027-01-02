# Quickstart: Checking the RamWorks

## Tests

```powershell
scripts\RunTests.ps1 -Build -Filter RamWorks
```

## By hand, on a //e with a 1 MB card

1. Open Machine configuration, pick "RamWorks III" in the Auxiliary row of the Slots tab with 1 MB of memory, and restart.
2. Boot a ProDOS disk to BASIC and enter the Monitor with `CALL -151`.
3. Enter `C073:5`. "Aux bank (RamWorks)" on the debugger's MMU panel is $05.
4. Press Ctrl+Reset. "Aux bank (RamWorks)" is $05 again.
5. Enter `C073:20`. "Aux bank (RamWorks)" is "$20 (not installed)".
6. Boot the owner's RamWorks disk and compare the memory it reports with 1 MB.
