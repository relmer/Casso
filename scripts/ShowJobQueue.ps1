<#
.SYNOPSIS
    Lists the build machine's active and recent jobs, with the title
    of the Claude session each came from. Jobs from a plain terminal have a dash there.

.DESCRIPTION
    Waited is a job's time in line, behind earlier jobs from its worktree and
    then for a slot. Worked is its time in a slot. Both are in minutes. A merge
    gate gets a slot for each step, and its waits between steps are in Worked.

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
#  was made, and ends with the job's id. The first ticket in a lane has it. A
#  ticket for a slot contains the job's step, see JobLane.ps1. It is empty for a
#  job from an older copy of these scripts, whose lane is its step.
$query = {
    param([int]$Recent)

    $root   = 'D:\casso'
    $now    = [DateTime]::UtcNow
    $queue  = @(Get-ChildItem "$root\queue" -Recurse -Filter '*.ticket' -ErrorAction Ignore | Sort-Object Name)
    $first  = @{}
    $states = [ordered]@{}
    $sent   = @{}
    $began  = @{}
    $memory = (Get-CimInstance Win32_ComputerSystem).TotalPhysicalMemory

    #  The same limit as in JobLane.ps1.
    $commit = (Get-CimInstance Win32_OperatingSystem).TotalVirtualMemorySize * 1KB
    $slots  = $memory -ge 64GB -and $commit -ge 150GB ? 2 : 1

    foreach ($ticket in $queue) {
        $lane       = $ticket.Directory.Name
        $ticks, $id = $ticket.BaseName -split '-', 2
        $hasLane    = -not $first.ContainsKey($lane)

        $first[$lane] = $true
        $sent[$id]  ??= [DateTime]::new([long]$ticks)
        $step         = ''

        try {
            $file = [System.IO.FileStream]::new($ticket.FullName, 'Open', 'Read', 'ReadWrite, Delete')
            $step = [System.IO.StreamReader]::new($file).ReadToEnd().Trim()
            $file.Dispose()
        }
        catch [System.IO.IOException] {
            #  The step ended.
            continue
        }

        #  A job from an older copy of these scripts has no file with its start,
        #  so the start of its current step is used.
        if (($step ? $step : $hasLane ? $lane : '') -in 'build', 'test') {
            $began[$id] ??= [System.IO.File]::GetLastWriteTimeUtc($ticket.FullName)
        }

        $state = switch ($step ? $step : $lane) {
            'waiting' { 'waiting' }
            'build'   { $step -or $hasLane ? 'building' : 'waiting to build' }
            'test'    { $step -or $hasLane ? 'testing'  : 'waiting to test' }
            default   { $hasLane           ? $null      : 'waiting for its worktree' }
        }

        $states[$id] = @(@($states[$id]) + @($state) | Where-Object { $_ } | Select-Object -Unique)
    }

    $active = @($states.Keys)

    $rows = foreach ($id in $active) {
        $request = Get-Content "$root\jobs\$id\request.json" -Raw -ErrorAction Ignore | ConvertFrom-Json
        $started = Get-Item "$root\jobs\$id\started" -ErrorAction Ignore
        $start   = $started ? $started.CreationTimeUtc : ($began[$id] ?? $now)

        [ordered]@{
            State   = $states[$id] ? (@($states[$id]) -join ', ') : 'starting'
            Job     = $request.Job
            Waited  = [Math]::Round(($start - $sent[$id]).TotalMinutes, 1)
            Worked  = $start -lt $now ? [Math]::Round(($now - $start).TotalMinutes, 1) : $null
            From    = $request.From
            Session = $request.Session
            Id      = $id
            Slots   = $slots
        }
    }

    $done = Get-ChildItem "$root\jobs" -Directory -Filter '2*' -ErrorAction Ignore | Where-Object Name -notin $active |
            Sort-Object Name -Descending | Select-Object -First $Recent

    $rows = @($rows) + @(foreach ($folder in $done) {
        $request = Get-Content "$($folder.FullName)\request.json" -Raw -ErrorAction Ignore | ConvertFrom-Json
        $result  = Get-Content "$($folder.FullName)\result.json" -Raw -ErrorAction Ignore | ConvertFrom-Json

        [ordered]@{
            State   = -not $result.Completed ? 'canceled' : $result.ExitCode -eq 0 ? 'passed' : 'failed'
            Job     = $request.Job
            Waited  = $result.Completed ? [Math]::Round($result.WaitSeconds / 60, 1) : $null
            Worked  = $result.Completed ? [Math]::Round($result.Seconds / 60, 1) : $null
            From    = $request.From
            Session = $request.Session
            Id      = $folder.Name
        }
    })

    ConvertTo-Json @($rows | Where-Object { $_ }) -Compress
}

#  The query is sent on standard input. Git's ssh, which is the one that Git Bash
#  runs, cuts off a command of more than about 8100 characters.
$text = "& { $query } $Recent"
$json = $text | & ssh -o BatchMode=yes -o ConnectTimeout=15 $BuildHost 'pwsh -NoProfile -OutputFormat Text -Command "& ([scriptblock]::Create([Console]::In.ReadToEnd()))"'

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

$table = $rows | Format-Table Session, State, Job, Waited, Worked, Worktree, Id -AutoSize

#  Without a window, PowerShell cuts lines off at 120 characters.
if ([Console]::IsOutputRedirected) {
    $table = ($table | Out-String -Width 300) -replace '(?m) +(?=\r?$)', ''
}

$table
