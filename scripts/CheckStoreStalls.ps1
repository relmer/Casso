<#
.SYNOPSIS
    Fails when a busy function builds a value on the stack and then copies it
    with wider loads, which stalls the processor.

.DESCRIPTION
    Disassembles a Release binary and looks for a load that needs the bytes
    of several narrower stores made just before it. The usual cause is an
    event or record filled in as a local and then copied into a buffer. Build
    it in the buffer instead: std::construct_at, emplace_back, or a reference
    to the entry.

    Only functions in BusyFunctions.txt fail the check, because most of a
    program runs once per click and the stall costs a few nanoseconds. Add a
    function there when it runs for each instruction, access or event. A
    function that the compiler inlined is in the listing under its caller.

    Needs Python, and a Release build: a Debug build copies everything.

.PARAMETER Binary
    The program or DLL to check. Default: x64\Release\Casso.exe.

.PARAMETER All
    List every hit in the binary, in busy functions or not. Never fails.

.OUTPUTS
    Exit code 0 when clean, 1 on any hit in a busy function.

.EXAMPLE
    scripts/CheckStoreStalls.ps1

.EXAMPLE
    scripts/CheckStoreStalls.ps1 -Binary x64\Release\ScenarioTests.dll -All
#>
param(
    [string] $Binary = (Join-Path $PSScriptRoot '..\x64\Release\Casso.exe'),
    [switch] $All
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

(Get-Process -Id $PID).PriorityClass = 'BelowNormal'

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$dumpbin = & $vswhere -latest -products * -find '**\Hostx64\x64\dumpbin.exe' | Select-Object -Last 1
$python  = (Get-Command python -ErrorAction SilentlyContinue)?.Source

if (-not $dumpbin) { throw 'Cannot locate dumpbin.exe. Install VS 2026 with the C++ tools.' }
if (-not $python)  { throw 'Python is not installed.' }
if (-not (Test-Path $Binary)) { throw "$Binary does not exist. Build Release first." }

$undname = Join-Path (Split-Path $dumpbin) 'undname.exe'
$scan    = @((Join-Path $PSScriptRoot 'CheckStoreStalls.py'), '--undname', $undname, '--busy', (Join-Path $PSScriptRoot 'BusyFunctions.txt'))

if ($All) { $scan += '--all' }

#  PowerShell 7.4 and later pass bytes between native programs as they are.
& $dumpbin /nologo /disasm:nobytes $Binary | & $python @scan
$code = $LASTEXITCODE

if ($code) {
    Write-Host 'A busy function copies a value right after building it on the stack. Build the value where it is stored.' -ForegroundColor Red
}

exit $code
