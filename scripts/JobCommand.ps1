<#
.SYNOPSIS
    Returns the script and arguments for a RunJob.ps1 or RunRemote.ps1 job.

.DESCRIPTION
    Dot-source this file. Get-JobCommand returns the whole job as one command.
    Get-JobPhase returns it as the steps the build machine runs. All of them run
    in one slot, see JobLane.ps1. The gate's kind is empty, because the gate gets
    a slot for each of its steps.

    {output} is replaced with the job's log folder.
#>

function Get-JobCommand {
    param([string]$Job, [string]$Configuration, [string]$Filter)

    $filterArgs = $Filter ? @('-Filter', $Filter) : @()

    switch ($Job) {
        'debug'    { return @('Build.ps1', '-Configuration', 'Debug', '-Platform', 'x64') }
        'release'  { return @('Build.ps1', '-Configuration', 'Release', '-Platform', 'x64') }
        'analysis' { return @('Build.ps1', '-Configuration', 'Debug', '-Platform', 'x64', '-Target', 'Rebuild', '-RunCodeAnalysis') }
        'unit'     { return @('RunTests.ps1', '-Build', '-Configuration', $Configuration) + $filterArgs }
        'asan'     { return @('RunTests.ps1', '-Build', '-Sanitize', '-Configuration', $Configuration) + $filterArgs }
        'scenario' { return @('RunTests.ps1', '-Build', '-Scenario', '-Configuration', $Configuration) + $filterArgs }
        'gate'     { return @('RunMergeGate.ps1', '-OutputDirectory', '{output}') }
        default    { throw "Unknown job '$Job'." }
    }
}





function Get-JobPhase {
    param([string]$Job, [string]$Configuration, [string]$Filter)

    $command = @(Get-JobCommand $Job $Configuration $Filter)
    $rest    = @($command | Select-Object -Skip 1)

    #  Analysis compiles with other options. In the same folder as the Debug
    #  build, x64\Debug, each of the two makes the next one compile every file.
    if ($Job -eq 'analysis') {
        $rest += @('-Property', 'CassoBuildFlavor=Analysis')
    }

    if ($command[0] -ne 'RunTests.ps1') {
        return @([ordered]@{ Kind = $Job -eq 'gate' ? '' : 'build'; Script = $command[0]; Arguments = $rest })
    }

    $build = @('-Configuration', $Configuration, '-Platform', 'x64') + ($Job -eq 'asan' ? @('-Sanitize') : @())

    return @(
        [ordered]@{ Kind = 'build'; Script = 'Build.ps1';    Arguments = $build }
        [ordered]@{ Kind = 'test';  Script = 'RunTests.ps1'; Arguments = @($rest | Where-Object { $_ -ne '-Build' }) }
    )
}
