<#
.SYNOPSIS
    Makes a commit of the working tree for RunJob.ps1 and RunRemote.ps1.

.DESCRIPTION
    Dot-source this file after setting $repoRoot. New-Snapshot returns the
    commit. It uses a temporary index, so the branch, the index, the working
    tree and the stash are not touched.
#>


#  Ignored files in these folders are test inputs, so the snapshot has them.
$kFixtureFolders = @('Disks', 'UnitTest/Fixtures', 'ScenarioTests/Fixtures')





#
#  Runs git in this checkout and returns its output. Throws when git fails.
#  The file monitor and the untracked cache are off, because either can be out
#  of date and a snapshot must have every change.
#
function Invoke-Git {
    param([string[]]$Arguments)

    $output = & git -C $repoRoot -c core.fsmonitor=false -c core.untrackedCache=false @Arguments 2>$null

    if ($LASTEXITCODE -ne 0) {
        throw "git $($Arguments -join ' ') failed with exit code $LASTEXITCODE."
    }

    return $output
}





#
#  Returns a commit with the working tree's contents: HEAD itself when nothing
#  differs from it, else a new commit on top of HEAD that no ref points to.
#
function New-Snapshot {
    $head     = Invoke-Git @('rev-parse', 'HEAD')
    $unmerged = Invoke-Git @('ls-files', '--unmerged')

    if ($unmerged) {
        throw 'This checkout has unresolved merge conflicts.'
    }

    $indexPath = Invoke-Git @('rev-parse', '--path-format=absolute', '--git-path', 'index')
    $tempIndex = Join-Path ([System.IO.Path]::GetTempPath()) "CassoRemote-index-$PID"
    $indexWas  = $env:GIT_INDEX_FILE

    try {
        #  A copy, so git compares only the files whose times have changed.
        Copy-Item -LiteralPath $indexPath -Destination $tempIndex -Force
        $env:GIT_INDEX_FILE = $tempIndex

        Invoke-Git @('add', '--all') | Out-Null

        $fixtures = @($kFixtureFolders | Where-Object { Test-Path -LiteralPath (Join-Path $repoRoot $_) })

        if ($fixtures) {
            Invoke-Git (@('add', '--force', '--') + $fixtures) | Out-Null
        }

        $tree = Invoke-Git @('write-tree')
    }
    finally {
        $env:GIT_INDEX_FILE = $indexWas
        Remove-Item -LiteralPath $tempIndex, "$tempIndex.lock" -Force -ErrorAction SilentlyContinue
    }

    if ($tree -eq (Invoke-Git @('rev-parse', 'HEAD^{tree}'))) {
        return $head
    }

    return Invoke-Git @('commit-tree', $tree, '-p', $head, '-m', "Snapshot of $repoRoot")
}
