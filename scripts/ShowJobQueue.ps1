<#
.SYNOPSIS
    Lists the build machine's active and recent jobs, with the title
    of the Claude session each came from. Jobs from a plain terminal have a dash there.

.PARAMETER BuildHost
    The SSH host of the build machine. Default: as for RunRemote.ps1.

.PARAMETER Recent
    How many finished jobs to list. Default: 5

.PARAMETER PassThru
    Return the jobs as objects, for a script, and print nothing.

.EXAMPLE
    .\scripts\ShowJobQueue.ps1
#>
[CmdletBinding()]
param(
    [string]$BuildHost = '',

    [ValidateRange(0, 100)]
    [int]$Recent = 5,

    [switch]$PassThru
)

$ErrorActionPreference = 'Stop'

if (-not $BuildHost) {
    $BuildHost = $env:CASSO_BUILD_HOST ? $env:CASSO_BUILD_HOST : (& git -C $PSScriptRoot config --get casso.buildHost)
}

if (-not $BuildHost) {
    throw 'No build machine is set. Pass -BuildHost, set CASSO_BUILD_HOST, or run: git config casso.buildHost <host>'
}

#  Runs on the build machine. A ticket's file name starts with the UTC time it
#  was made, and ends with the job's id. The first ticket in a lane has it.
$query = {
    param([int]$Recent)

    $root   = 'D:\casso'
    $now    = [DateTime]::UtcNow
    $queue  = @(Get-ChildItem "$root\queue" -Recurse -Filter '*.ticket' -ErrorAction Ignore | Sort-Object Name)
    $first  = @{}
    $states = [ordered]@{}
    $sent   = @{}

    foreach ($ticket in $queue) {
        $lane       = $ticket.Directory.Name
        $ticks, $id = $ticket.BaseName -split '-', 2
        $hasLane    = -not $first.ContainsKey($lane)

        $first[$lane] = $true
        $sent[$id]  ??= [DateTime]::new([long]$ticks)
        $states[$id]  = @($states[$id]) + @(switch ($lane) {
            'build' { $hasLane ? 'building' : 'waiting to build' }
            'test'  { $hasLane ? 'testing'  : 'waiting to test' }
            default { $hasLane ? $null      : 'waiting for its worktree' }
        }) | Where-Object { $_ }
    }

    $active = @($states.Keys)

    $rows = foreach ($id in $active) {
        $request = Get-Content "$root\jobs\$id\request.json" -Raw -ErrorAction Ignore | ConvertFrom-Json

        [ordered]@{
            State   = $states[$id] ? (@($states[$id]) -join ', ') : 'starting'
            Job     = $request.Job
            Minutes = [Math]::Round(($now - $sent[$id]).TotalMinutes, 1)
            From    = $request.From
            Session = $request.Session
            Id      = $id
        }
    }

    $done = Get-ChildItem "$root\jobs" -Directory -ErrorAction Ignore | Where-Object Name -notin $active |
            Sort-Object Name -Descending | Select-Object -First $Recent

    $rows = @($rows) + @(foreach ($folder in $done) {
        $request = Get-Content "$($folder.FullName)\request.json" -Raw -ErrorAction Ignore | ConvertFrom-Json
        $result  = Get-Content "$($folder.FullName)\result.json" -Raw -ErrorAction Ignore | ConvertFrom-Json

        [ordered]@{
            State   = -not $result.Completed ? 'canceled' : $result.ExitCode -eq 0 ? 'passed' : 'failed'
            Job     = $request.Job
            Minutes = $result.Completed ? [Math]::Round($result.Seconds / 60, 1) : $null
            From    = $request.From
            Session = $request.Session
            Id      = $folder.Name
        }
    })

    ConvertTo-Json @($rows | Where-Object { $_ }) -Compress
}

$text    = "& { $query } $Recent"
$encoded = [Convert]::ToBase64String([System.Text.Encoding]::Unicode.GetBytes($text))
$json    = & ssh -n -o BatchMode=yes -o ConnectTimeout=15 $BuildHost "pwsh -NoProfile -OutputFormat Text -EncodedCommand $encoded"

if ($LASTEXITCODE -ne 0) {
    throw "Could not read the queue on '$BuildHost' (exit code $LASTEXITCODE)."
}

$rows = @($json | ConvertFrom-Json)

if ($PassThru) {
    return $rows
}

if (-not ($rows | Where-Object State -notin 'passed', 'failed', 'canceled')) {
    Write-Host 'No jobs are running or waiting.'
}

foreach ($row in $rows) {
    $worktree = $row.From ? (Split-Path ($row.From -replace '^\S+ ', '') -Leaf) : ''

    $row | Add-Member Worktree $worktree
    $row.Session = $row.Session ? $row.Session : '-'
}

$rows | Format-Table Session, State, Job, Minutes, Worktree, Id -AutoSize
