<#
.SYNOPSIS
    The build machine's lanes: each has one user at a time, in order.

.DESCRIPTION
    Dot-source this file. RemoteJob.ps1 and RunMergeGate.ps1 use it on the build
    machine, so jobs from several worktrees can overlap safely:

      build        one build at a time, because each one uses every core
      test         one test run at a time
      tree-<name>  one job at a time in a worktree's work folder

    A lane is a folder of ticket files and a lock file, in the folder that
    CASSO_JOB_LANES is set to. Windows deletes a ticket and releases a lock when
    the process that opened them ends, however it ends, so a killed job never
    blocks a lane.
#>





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
    #  that can be deleted was left by a power loss.
    foreach ($other in $ahead) {
        Remove-Item -LiteralPath $other.FullName -Force -ErrorAction SilentlyContinue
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

    if ($Ticket.Lane -eq 'test') {
        Set-TestLink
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
#  Points the folders where the tests look for disks and tools at the ones this
#  job's client sent. A folder the client doesn't have gets no link, so the same
#  tests are skipped. The links are shared by every job, so this runs each time
#  a job gets the test lane.
#
#  CASSO_JOB_FILES has the folders as JSON: link path to target path.
#
function Set-TestLink {
    if (-not $env:CASSO_JOB_FILES) {
        return
    }

    $links = $env:CASSO_JOB_FILES | ConvertFrom-Json -AsHashtable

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
