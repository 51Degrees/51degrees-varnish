<#
.SYNOPSIS
    Runs apt-get with a time limit on each attempt to reach the package
    mirror, and runs it again when it fails.

.DESCRIPTION
    apt-get can wait without end on a package mirror that stops sending, so
    each attempt that reaches the mirror runs under timeout, which ends it
    after Seconds. apt's own retry and connection time limits are set as
    well. When an attempt fails, for any reason, it runs again, up to
    Attempts in all, and then the script fails with apt-get's last exit code.

    apt-get reads only Ubuntu's own sources, which have every package the
    builds install. The runner also lists other companies' repositories, and
    an update fails when any one of them refuses it.

    An install first downloads the packages, in those attempts, and then
    installs them from what was downloaded, once, under InstallSeconds. apt
    keeps what an attempt downloaded, so the next attempt fetches only the
    rest, and a time limit that ends a download never leaves dpkg part way
    through installing a package.

    The limits come from the runners. A mirror that was sending sent as
    slowly as 68.8 kB/s, 15 MB in 220 seconds, and the longest download, 66
    MB, took 261 seconds. An update took up to 64 seconds. A mirror that
    stopped sending never started again within an attempt: each such attempt
    ran to its full limit, and a later attempt fetched the rest. So an
    attempt may take 90 seconds, more than the slowest update, and a
    download slower than that finishes over several attempts. Ten attempts
    give 900 seconds, three times the slowest download seen. Installing from
    the downloaded packages took at most 18.6 seconds, and InstallSeconds
    gives it 300.

.PARAMETER Arguments
    What apt-get is to do, such as update, or install and the package names.
    The script adds -y.

.PARAMETER Attempts
    How many times apt-get tries to reach the mirror before the script fails.

.PARAMETER Seconds
    How long each attempt to reach the mirror may take.

.PARAMETER InstallSeconds
    How long installing the downloaded packages may take.

.PARAMETER UbuntuSources
    The file that lists Ubuntu's own sources. Where it is missing, apt-get
    reads every source the machine lists.
#>
param(
    [Parameter(Mandatory)][string[]]$Arguments,
    [int]$Attempts = 10,
    [int]$Seconds = 90,
    [int]$InstallSeconds = 300,
    [string]$UbuntuSources = '/etc/apt/sources.list.d/ubuntu.sources'
)
$ErrorActionPreference = "Stop"
# The exit code decides whether apt-get runs again.
$PSNativeCommandUseErrorActionPreference = $false

$options = '-o', 'Acquire::Retries=3', '-o', 'Acquire::http::Timeout=30', '-o', 'Acquire::https::Timeout=30'
if (Test-Path $UbuntuSources) {
    # A folder named - does not exist, so no other source is read.
    $options += '-o', "Dir::Etc::SourceList=$UbuntuSources", '-o', 'Dir::Etc::SourceParts=-'
}

# Runs apt-get with the arguments given, under the time limit of an attempt,
# until it succeeds or the attempts run out.
function Invoke-Attempts([string[]]$AptArguments) {
    for ($attempt = 1; ; $attempt++) {
        sudo timeout --kill-after=30 $Seconds apt-get -y @options @AptArguments
        $code = $LASTEXITCODE
        if ($code -eq 0) {
            return
        }
        if ($attempt -ge $Attempts) {
            throw "apt-get $($AptArguments -join ' ') failed $Attempts times, the last with exit code $code"
        }
        # timeout exits with 124 when the time limit ends apt-get.
        Write-Output "apt-get $($AptArguments[0]) ended with exit code $code, so it runs again, attempt $($attempt + 1) of $Attempts"
    }
}

if ($Arguments[0] -eq 'install') {
    $rest = @($Arguments | Select-Object -Skip 1)
    Invoke-Attempts (@('install', '--download-only') + $rest)
    sudo timeout --kill-after=30 $InstallSeconds apt-get -y @options @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "apt-get $($Arguments -join ' ') failed with exit code $LASTEXITCODE once its packages were downloaded"
    }
}
else {
    Invoke-Attempts $Arguments
}
