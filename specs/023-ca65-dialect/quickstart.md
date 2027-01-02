# Quickstart: ca65 Assembler Dialect

```powershell
pwsh -File scripts/Build.ps1 -Configuration Debug -Platform x64
pwsh -File scripts/RunTests.ps1 -Configuration Debug -Platform x64 -Filter "FullyQualifiedName~Ca65"
```

Compare Casso's output with real `ca65` and `ld65`:

```powershell
pwsh -File scripts/RunCa65Oracles.ps1 -Cc65Root <cc65 folder>
```
