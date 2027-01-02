# Checks that a performance run that gives no results fails the job, rather
# than leaving the graph without a point for that night. Run it with
# Invoke-Pester ci/run-performance-tests.Tests.ps1.

BeforeAll {
    $script:Repo = (Get-Item $PSScriptRoot/..).FullName

    # Runs ci/run-performance-tests.ps1 as CI does, from a folder standing in
    # for common-ci, in a copy of the repository where apt-get, CMake and the
    # publish step are stand-ins. CMake puts RunPerf in the build folder as
    # runPerf.sh. Gives the output, the exit code and whether the results
    # were published.
    function Invoke-PerformanceStep ([string]$RunPerf, [string]$Name = 'Ubuntu_DD', [string[]]$Assets = @()) {
        $root = New-Item -ItemType Directory -Path (Join-Path $TestDrive ([guid]::NewGuid()))
        $repo = New-Item -ItemType Directory -Path "$root/repo/ci"
        Copy-Item "$script:Repo/ci/run-performance-tests.ps1" $repo
        Set-Content "$repo/invoke-apt-get.ps1" 'param($Arguments)'
        $performance = New-Item -ItemType Directory -Path "$root/repo/tests/performance"
        Copy-Item $RunPerf "$performance/runPerf.sh"

        $common = New-Item -ItemType Directory -Path "$root/common"
        $steps = New-Item -ItemType Directory -Path "$common/steps"
        Set-Content "$steps/publish-performance-results.ps1" @'
param($SourceFile, $Name, $RepoName)
Set-Content (Join-Path $PSScriptRoot 'published') $SourceFile
'@
        $assetsFolder = New-Item -ItemType Directory -Path "$common/assets"
        foreach ($asset in $Assets) {
            New-Item -ItemType File -Path (Join-Path $assetsFolder $asset) | Out-Null
        }

        $tools = New-Item -ItemType Directory -Path "$root/tools"
        Set-Content "$tools/cmake" "#!/bin/sh`ncp ../runPerf.sh . && chmod +x runPerf.sh"
        chmod +x "$tools/cmake"

        Push-Location $common
        try {
            $path = $env:PATH
            $env:PATH = "$tools$([IO.Path]::PathSeparator)$path"
            $output = pwsh -NoProfile -File "$root/repo/ci/run-performance-tests.ps1" -RepoName "$root/repo" -Name $Name 2>&1 |
                Out-String
            $code = $LASTEXITCODE
        } finally {
            $env:PATH = $path
            Pop-Location
        }
        return [pscustomobject]@{
            Output = $output
            ExitCode = $code
            Published = Test-Path "$steps/published"
        }
    }
}

Describe 'run-performance-tests.ps1' -Skip:(!$IsLinux) {
    It 'fails the job when the data file is <Case>' -ForEach @(
        @{ Case = 'missing'; Assets = @() }
        @{ Case = 'empty'; Assets = @('TAC-HashV41.hash') }
    ) {
        $result = Invoke-PerformanceStep "$script:Repo/tests/performance/runPerf.sh" -Assets $Assets

        $result.Output | Should -Match 'TAC-HashV41\.hash is missing or empty'
        $result.ExitCode | Should -Not -Be 0
        $result.Published | Should -BeFalse
    }

    It 'fails the job when the run gives no results for any other reason' {
        $runPerf = Join-Path $TestDrive 'failing.sh'
        Set-Content $runPerf "#!/bin/sh`necho 'Not a licensed data file: Lite'`nexit 1"

        $result = Invoke-PerformanceStep $runPerf

        $result.ExitCode | Should -Not -Be 0
        $result.Published | Should -BeFalse
    }

    It 'publishes the results of a run that gave them' {
        $runPerf = Join-Path $TestDrive 'passing.sh'
        Set-Content $runPerf "#!/bin/sh`necho '{}' > results.json"

        $result = Invoke-PerformanceStep $runPerf

        $result.ExitCode | Should -Be 0
        $result.Published | Should -BeTrue
    }
}
