# Checks that the curl example's Dockerfile fetches its packages again when
# Ubuntu's archive does not answer. It runs the Dockerfile's own command, with
# stand-ins for apt-get, sleep, and timeout, so no time limit ends anything here.
# Run it with Invoke-Pester ci/docker-example.Tests.ps1.

BeforeAll {
    $dockerfile = Get-Content -Raw (Join-Path $PSScriptRoot '../examples/curl/Dockerfile')
    $script:Command = [regex]::Match($dockerfile, '(?ms)^RUN ((?:(?!^RUN ).)*?apt-get.*?[^\\])\n').Groups[1].Value

    # Each stand-in adds its arguments to calls. timeout runs the command it is
    # given. apt-get fails while the file named after the action, update,
    # download or install, holds a count above 0.
    $script:Bin = New-Item -ItemType Directory (Join-Path $TestDrive 'bin')
    Set-Content "$script:Bin/timeout" @'
#!/bin/sh
echo "timeout $*" >> "$(dirname "$0")/calls"
shift 2
exec "$@"
'@
    Set-Content "$script:Bin/apt-get" @'
#!/bin/sh
cd "$(dirname "$0")"
echo "apt-get $*" >> calls
case " $* " in
*" update "*) action=update ;;
*" --download-only "*) action=download ;;
*) action=install ;;
esac
left=$(cat $action)
[ "$left" -gt 0 ] || exit 0
echo $((left - 1)) > $action
exit 100
'@
    Set-Content "$script:Bin/sleep" @'
#!/bin/sh
echo "sleep $*" >> "$(dirname "$0")/calls"
'@
    chmod +x "$script:Bin/timeout" "$script:Bin/apt-get" "$script:Bin/sleep"

    function Invoke-Packages ([int]$FailedUpdates, [int]$FailedDownloads, [int]$FailedInstalls) {
        Set-Content "$script:Bin/update" $FailedUpdates
        Set-Content "$script:Bin/download" $FailedDownloads
        Set-Content "$script:Bin/install" $FailedInstalls
        Set-Content "$script:Bin/calls" '' -NoNewline
        $path = $env:PATH
        try {
            $env:PATH = "$($script:Bin):$path"
            $script:Output = sh -c $script:Command 2>&1 | Out-String
            $script:ExitCode = $LASTEXITCODE
        } finally {
            $env:PATH = $path
        }
        $calls = @(Get-Content "$script:Bin/calls")
        $script:AptCalls = @($calls -match '^apt-get ')
        $script:Updates = @($calls -match '^timeout .* update$')
        $script:Downloads = @($calls -match '^timeout .* --download-only ')
        $script:Installs = @($calls -match '^(timeout .* )?apt-get .* install ' -notmatch '--download-only')
        $script:Waits = @($calls -match '^sleep ')
    }
}

Describe 'The packages of the curl example' {
    It 'are fetched and installed once when the archive answers' {
        Invoke-Packages 0 0 0

        $script:ExitCode | Should -Be 0 -Because $script:Output
        $script:Updates.Count | Should -Be 1
        $script:Downloads.Count | Should -Be 1
        $script:Installs.Count | Should -Be 1
        $script:Waits.Count | Should -Be 0
        ($script:Downloads[0] -split ' install ')[1].Replace('--download-only ', '') |
            Should -Be ($script:Installs[0] -split ' install ')[1]
    }

    It 'are fetched again, 60 seconds later, when the update fails' {
        Invoke-Packages 2 0 0

        $script:ExitCode | Should -Be 0 -Because $script:Output
        $script:Updates.Count | Should -Be 3
        $script:Downloads.Count | Should -Be 1
        $script:Installs.Count | Should -Be 1
        $script:Waits | Should -Be @('sleep 60', 'sleep 60')
    }

    It 'are fetched again, 60 seconds later and without another update, when the download fails' {
        Invoke-Packages 0 2 0

        $script:ExitCode | Should -Be 0 -Because $script:Output
        $script:Updates.Count | Should -Be 1
        $script:Downloads.Count | Should -Be 3
        $script:Installs.Count | Should -Be 1
        $script:Waits | Should -Be @('sleep 60', 'sleep 60')
    }

    It 'fail the build after 10 failed <_> attempts' -ForEach @('update', 'download') {
        Invoke-Packages ($_ -eq 'update' ? 99 : 0) ($_ -eq 'download' ? 99 : 0) 0

        $script:ExitCode | Should -Not -Be 0
        ($_ -eq 'update' ? $script:Updates : $script:Downloads).Count | Should -Be 10
        $script:Installs.Count | Should -Be 0
        $script:Waits.Count | Should -Be 9
    }

    It 'have 10 attempts for the download however many the update took' {
        Invoke-Packages 9 9 0

        $script:ExitCode | Should -Be 0 -Because $script:Output
        $script:Updates.Count | Should -Be 10
        $script:Downloads.Count | Should -Be 10
        $script:Waits.Count | Should -Be 18
    }

    It 'fail the build at once when the install from the fetched packages fails' {
        Invoke-Packages 0 0 1

        $script:ExitCode | Should -Not -Be 0
        $script:Installs.Count | Should -Be 1
        $script:Waits.Count | Should -Be 0
    }

    It 'have a time limit on each fetch but none on the install, and the limits apt has for itself' {
        Invoke-Packages 1 1 0

        $script:AptCalls.Count | Should -Be 5
        $script:Updates | Should -HaveCount 2
        $script:Updates | ForEach-Object {
            $_ | Should -Match '^timeout --kill-after=30 90 apt-get '
        }
        $script:Downloads | Should -HaveCount 2
        $script:Downloads | ForEach-Object {
            $_ | Should -Match '^timeout --kill-after=30 300 apt-get '
        }
        $script:Installs | Should -HaveCount 1
        $script:Installs[0] | Should -Match '^apt-get '
        $script:AptCalls | ForEach-Object {
            $_ | Should -Match ' -y -o Acquire::Retries=3 -o Acquire::http::Timeout=30 -o Acquire::https::Timeout=30 '
        }
    }

    It 'need every package list, as an update otherwise only warns' {
        Invoke-Packages 0 0 0

        $script:Updates[0] | Should -Match ' -o APT::Update::Error-Mode=any '
    }
}
