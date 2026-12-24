<#
.SYNOPSIS
    Builds apple2.lib and apple2enh.lib from a cc65 tree's libsrc folder with
    that tree's tools.

.DESCRIPTION
    A cc65 source tree has no built libraries, and its makefile needs GNU make.
    This script runs the same commands as the makefile's library rule: cc65 and
    ca65 on every source of the target's folders, then ar65 on the objects in
    order of file name.

    The libraries are test inputs for the linker comparison. They are not part
    of Casso and are not committed.

.PARAMETER Cc65Root
    The folder of a cc65 source tree with built tools. It has the bin, libsrc,
    include, and asminc folders.

.PARAMETER OutputFolder
    Where the libraries are written. The objects are in a subfolder for each
    target.

.PARAMETER Target
    The targets to build. Default: apple2 and apple2enh.

.EXAMPLE
    scripts/BuildCc65TestLibrary.ps1 -Cc65Root C:\cc65 -OutputFolder C:\temp\cc65lib

.NOTES
    Exit codes: 0 = every library was built, 1 = a source failed
#>
[CmdletBinding()]
param (
    [Parameter(Mandatory)]
    [string]$Cc65Root,

    [Parameter(Mandatory)]
    [string]$OutputFolder,

    [ValidateSet('apple2', 'apple2enh')]
    [string[]]$Target = @('apple2', 'apple2enh')
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$root    = (Resolve-Path $Cc65Root).Path
$libsrc  = Join-Path $root 'libsrc'
$ca65    = Join-Path $root 'bin/ca65.exe'
$cc65    = Join-Path $root 'bin/cc65.exe'
$ar65    = Join-Path $root 'bin/ar65.exe'
$asminc  = Join-Path $root 'asminc'
$include = Join-Path $root 'include'

#  The folders the makefile reads for both Apple II targets, after the
#  target's own folder.
$sharedFolders = @('common', 'conio', 'dbg', 'em', 'joystick', 'mouse', 'runtime', 'serial', 'tgi', 'zlib')

foreach ($tool in @($ca65, $cc65, $ar65)) {
    if (-not (Test-Path $tool)) {
        throw "Not found: $tool"
    }
}

New-Item -ItemType Directory -Force $OutputFolder | Out-Null
$output = (Resolve-Path $OutputFolder).Path
$failed = $false

foreach ($name in $Target) {
    $work = Join-Path $output $name
    New-Item -ItemType Directory -Force $work | Out-Null

    #  A source in the target's folder replaces one with the same file name in
    #  a shared folder, as the makefile's vpath does.
    $sources = [ordered]@{}

    foreach ($folder in @('apple2') + $sharedFolders) {
        foreach ($file in Get-ChildItem (Join-Path $libsrc $folder) -File | Where-Object { $_.Extension -in '.s', '.c' }) {
            $object = $file.BaseName + '.o'

            if (-not $sources.Contains($object)) {
                $sources[$object] = "$folder/$($file.Name)"
            }
        }
    }

    $results = $sources.GetEnumerator() | ForEach-Object -ThrottleLimit ([Environment]::ProcessorCount) -Parallel {
        $object   = Join-Path $using:work $_.Key
        $source   = $_.Value
        $assembly = $source
        $log      = @()
        $code     = 0

        Set-Location $using:libsrc

        if ($source.EndsWith('.c')) {
            $assembly = [IO.Path]::ChangeExtension($object, '.s')
            $log     += & $using:cc65 -t $using:name -g -Or -W error -I $using:include -o $assembly $source 2>&1
            $code     = $LASTEXITCODE
        }

        if ($code -eq 0) {
            $log += & $using:ca65 -t $using:name -g -I $using:asminc -o $object $assembly 2>&1
            $code = $LASTEXITCODE
        }

        [pscustomobject]@{ Source = $source; Object = $object; Failed = $code -ne 0; Log = $log }
    }

    foreach ($result in $results | Where-Object Failed) {
        Write-Host "FAILED  $name  $($result.Source)"
        $result.Log | ForEach-Object { Write-Host "    $_" }
        $failed = $true
    }

    $library = Join-Path $output "$name.lib"
    $objects = @($results | Where-Object { -not $_.Failed } | Sort-Object { [IO.Path]::GetFileName($_.Object) } -Culture '' | ForEach-Object { [IO.Path]::GetFileName($_.Object) })

    Remove-Item $library -ErrorAction Ignore
    #  Run from the objects' folder without paths: the full paths are longer
    #  than a command line can be.
    Push-Location $work
    & $ar65 a $library @objects
    Pop-Location

    if ($LASTEXITCODE -ne 0) {
        $failed = $true
    }

    Write-Host ("{0}: {1} objects, {2:N0} bytes" -f $library, $objects.Count, (Get-Item $library).Length)
}

exit ($failed ? 1 : 0)
