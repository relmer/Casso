<#
.SYNOPSIS
    The build machine's lanes and slots: each has one user at a time, in order.

.DESCRIPTION
    Dot-source this file. RemoteJob.ps1 and RunMergeGate.ps1 use it on the build
    machine, so jobs from several worktrees can overlap safely:

      build, test  the two slots. A job gets in line for both, uses the one it
                   gets first from its build to the end of its tests, and
                   deletes its other ticket
      tree-<name>  one job at a time in a worktree's work folder

    The slots have those names because older copies of these scripts build in
    one and test in the other. A mix of old and new jobs never has more than two
    running.

    A machine has one slot when it has less memory than $kTwoSlotMemory, or when
    its commit limit, which is memory plus page files, is too low for two builds
    that peak at the same time.

    A lane is a folder of ticket files and a lock file, in the folder that
    CASSO_JOB_LANES is set to. Windows deletes a ticket and releases a lock when
    the process that opened them ends, however it ends, so a killed job never
    blocks a lane.
#>

$kTwoSlotMemory = 64GB

#  The most that one build is expected to commit. A build measured on 2026-12-23
#  reached 58 GB, mostly precompiled headers that each cl.exe reserves in full.
$kJobCommit = 75GB





#
#  Gets in line for a lane. Pass the ticket to Enter-JobLane until it returns
#  true, and to Exit-JobLane when done.
#
function New-LaneTicket {
    param([string]$Lane)

    $folder = Join-Path $env:CASSO_JOB_LANES $Lane
    $name   = '{0:D20}-{1}.ticket' -f [DateTime]::UtcNow.Ticks, $env:CASSO_JOB_ID

    New-Item -ItemType Directory -Force $folder | Out-Null

    #  The last argument must be the enum value. The string 'DeleteOnClose'
    #  selects the overload that takes a bool, and the ticket is never deleted.
    $file = [System.IO.FileStream]::new((Join-Path $folder $name), 'CreateNew', 'Write', 'Read', 4096, [System.IO.FileOptions]::DeleteOnClose)

    return [pscustomobject]@{ Lane = $Lane; Folder = $folder; Name = $name; File = $file; Lock = $null; Ahead = 0 }
}





#
#  Returns whether the ticket has the lane. Does not wait.
#
function Enter-JobLane {
    param($Ticket)

    if ($Ticket.Lock) {
        return $true
    }

    $ahead = @(Get-ChildItem $Ticket.Folder -Filter '*.ticket' | Where-Object { [string]::CompareOrdinal($_.Name, $Ticket.Name) -lt 0 })

    #  Windows does not allow a ticket to be deleted while its process runs. One
    #  that can be deleted was left by a power loss. Remove-Item can end the script
    #  when another process deletes the file first, and File.Delete does not.
    foreach ($other in $ahead) {
        try {
            [System.IO.File]::Delete($other.FullName)
        }
        catch [System.IO.IOException], [System.UnauthorizedAccessException] {
            #  In use.
        }
    }

    $Ticket.Ahead = @($ahead | Where-Object { Test-Path -LiteralPath $_.FullName }).Count

    if ($Ticket.Ahead -gt 0) {
        return $false
    }

    #  The lock covers the moment when two tickets are made at the same time.
    try {
        $Ticket.Lock = [System.IO.FileStream]::new((Join-Path $Ticket.Folder 'lock'), 'OpenOrCreate', 'ReadWrite', 'None')
    }
    catch [System.IO.IOException] {
        return $false
    }

    return $true
}





function Wait-JobLane {
    param([string]$Lane, [string]$Label)

    $ticket   = New-LaneTicket $Lane
    $reported = -1

    while (-not (Enter-JobLane $ticket)) {
        if ($ticket.Ahead -ne $reported) {
            Write-Host "Waiting for ${Label}: $($ticket.Ahead) ahead."
            $reported = $ticket.Ahead
        }

        Start-Sleep -Milliseconds 500
    }

    return $ticket
}





function Exit-JobLane {
    param($Ticket)

    if ($Ticket.Lock) {
        $Ticket.Lock.Dispose()
    }

    $Ticket.File.Dispose()
}





#
#  Writes a job's current step in its tickets, for ShowJobQueue.ps1 and vmtop:
#  waiting, build or test. The text always has the same length, so a reader never
#  gets part of it.
#
function Set-SlotStep {
    param($Ticket, [string]$Step)

    $bytes = [System.Text.Encoding]::ASCII.GetBytes($Step.PadRight(8))

    foreach ($line in $Ticket.Lines) {
        $line.File.Position = 0
        $line.File.Write($bytes, 0, $bytes.Length)
        $line.File.Flush()
    }
}





#
#  Gets in line for a slot. Pass the ticket to Enter-JobSlot until it returns
#  true, and to Exit-JobSlot when done.
#
function New-SlotTicket {
    $memory = (Get-CimInstance Win32_ComputerSystem).TotalPhysicalMemory
    $commit = (Get-CimInstance Win32_OperatingSystem).TotalVirtualMemorySize * 1KB
    $hasTwo = $memory -ge $kTwoSlotMemory -and $commit -ge 2 * $kJobCommit
    $lanes  = $hasTwo ? @('build', 'test') : @('build')
    $ticket = [pscustomobject]@{ Lines = @($lanes | ForEach-Object { New-LaneTicket $_ }); HasSlot = $false; Ahead = 0 }

    Set-SlotStep $ticket 'waiting'
    return $ticket
}





#
#  Returns whether a job in the other slot leaves too little memory for this one.
#
function Test-SlotMemory {
    param($Ticket, $Line)

    foreach ($other in $Ticket.Lines | Where-Object { $_ -ne $Line }) {
        try {
            [System.IO.FileStream]::new((Join-Path $other.Folder 'lock'), 'OpenOrCreate', 'ReadWrite', 'None').Dispose()
        }
        catch [System.IO.IOException] {
            return (Get-CimInstance Win32_OperatingSystem).FreeVirtualMemory * 1KB -lt $kJobCommit
        }
    }

    return $false
}





#
#  Returns whether the ticket has a slot. Does not wait.
#
function Enter-JobSlot {
    param($Ticket, [string]$Step)

    if ($Ticket.HasSlot) {
        return $true
    }

    foreach ($line in $Ticket.Lines) {
        if (-not (Enter-JobLane $line)) {
            continue
        }

        if (Test-SlotMemory $Ticket $line) {
            $line.Lock.Dispose()
            $line.Lock = $null
            continue
        }

        $Ticket.Lines | Where-Object { $_ -ne $line } | ForEach-Object { Exit-JobLane $_ }

        $Ticket.Lines   = @($line)
        $Ticket.HasSlot = $true

        Set-SlotStep $Ticket $Step
        return $true
    }

    $Ticket.Ahead = ($Ticket.Lines.Ahead | Measure-Object -Minimum).Minimum
    return $false
}





function Wait-JobSlot {
    param([string]$Step)

    $ticket   = New-SlotTicket
    $reported = -1

    while (-not (Enter-JobSlot $ticket $Step)) {
        if ($ticket.Ahead -ne $reported) {
            Write-Host "Waiting for a slot: $($ticket.Ahead) ahead."
            $reported = $ticket.Ahead
        }

        Start-Sleep -Milliseconds 500
    }

    return $ticket
}





function Exit-JobSlot {
    param($Ticket)

    $Ticket.Lines | ForEach-Object { Exit-JobLane $_ }
}





#
#  Points the folders where the tests look for disks and tools at the ones this
#  job's client sent, and returns an open file. Dispose of it after the tests.
#  Every job shares the links, so they change only when no other job has the file
#  open. Call this before getting in line for a slot: a job that has a slot must
#  never wait for one that is in line.
#
function Wait-TestLink {
    $path     = Join-Path $env:CASSO_JOB_LANES 'test-files.lock'
    $reported = $false

    New-Item -ItemType Directory -Force $env:CASSO_JOB_LANES | Out-Null

    while ($true) {
        $shared = Open-TestLock $path 'Read' 'Read'

        if ($shared) {
            if (Test-TestLink) {
                return $shared
            }

            $shared.Dispose()
        }

        $changing = Open-TestLock $path 'ReadWrite' 'None'

        if ($changing) {
            try {
                Set-TestLink
            }
            finally {
                $changing.Dispose()
            }

            continue
        }

        if (-not $reported) {
            Write-Host 'Waiting for jobs that test with other files.'
            $reported = $true
        }

        Start-Sleep -Milliseconds 500
    }
}





#
#  Returns the open file, or null when another job has it open.
#
function Open-TestLock {
    param([string]$Path, [string]$Access, [string]$Share)

    try {
        return [System.IO.FileStream]::new($Path, 'OpenOrCreate', $Access, $Share)
    }
    catch [System.IO.IOException] {
        return $null
    }
}





#
#  CASSO_JOB_FILES has the folders as JSON: link path to target path.
#
function Get-TestLink {
    return $env:CASSO_JOB_FILES ? ($env:CASSO_JOB_FILES | ConvertFrom-Json -AsHashtable) : @{}
}





#
#  Returns whether every link has the target this job needs.
#
function Test-TestLink {
    $links = Get-TestLink

    foreach ($link in $links.Keys) {
        $existing = Get-Item -LiteralPath $link -Force -ErrorAction SilentlyContinue

        if ([string]$existing.Target -ne $links[$link] -or ($existing -and $existing.LinkType -ne 'Junction')) {
            return $false
        }
    }

    return $true
}





#
#  Makes the links. A folder the client doesn't have gets no link, so the same
#  tests are skipped.
#
function Set-TestLink {
    $links = Get-TestLink

    foreach ($link in $links.Keys) {
        $target   = $links[$link]
        $existing = Get-Item -LiteralPath $link -Force -ErrorAction SilentlyContinue

        if ($existing) {
            if ($existing.LinkType -ne 'Junction') {
                throw "$link is a real folder, and the tests need a link there."
            }

            #  Deletes the link and not the files in its target.
            [System.IO.Directory]::Delete($link)
        }

        if ($target) {
            if (-not (Test-Path -LiteralPath $target)) {
                throw "The test files in $target are missing."
            }

            New-Item -ItemType Junction -Path $link -Target $target -Force | Out-Null
        }
    }
}
