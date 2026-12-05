<#
.SYNOPSIS
Builds a release tarball with configure, make and make install, and runs the
examples and their tests against it.

.DESCRIPTION
Nothing from this checkout is built. The tarball is unpacked twice into an
empty folder, and each copy is built with its own configure, as a customer
who downloads it from the GitHub release does.

The test copy is built with --with-config=test, and make check runs the
module tests and the example tests in tests/examples, once with the free
Lite data files and once with the paid Device Detection file in place of
the Lite one, as the integration tests do. Some example tests run only on
the Lite file, such as liteDataFile.vtc, and some only on a paid one, such
as enterpriseDataFile.vtc and javascript.vtc, so each test, the module
tests as well as the example tests, must pass in at least one of the two
runs, and none may fail in either.

The install copy is built as a release, installed with sudo make install,
and each example from its make examples-run is started in Varnish with the
installed modules, which a request through it must reach.

The tarball holds no data files, so they go where its build looks for them
by default. A data file that is missing fails the run before anything is
built.

.PARAMETER Package
The tarball attached to the GitHub release.

.PARAMETER Assets
The folder holding the data files, under the names common-ci's fetch-assets
step gives them.

.PARAMETER WorkFolder
An empty folder outside any checkout, which the tarball is unpacked in.

.PARAMETER ResultsFolder
The folder the JUnit file of each make check run is written to.
#>
param(
    [Parameter(Mandatory)][string]$Package,
    [Parameter(Mandatory)][string]$Assets,
    [Parameter(Mandatory)][string]$WorkFolder,
    [Parameter(Mandatory)][string]$ResultsFolder
)
$ErrorActionPreference = "Stop"
$PSNativeCommandUseErrorActionPreference = $true

# The free files, each where the build looks for it by default, with the
# asset it comes from.
$FreeDataFiles = [ordered]@{
    'cxx/data/device-detection/51Degrees-LiteV4.1.hash' = '51Degrees-LiteV4.1.hash'
    'cxx/data/ip-intelligence/51Degrees-IPIV4AsnIpiV41.ipi' = '51Degrees-IPIV4AsnIpiV41.ipi'
    'cxx/data/ip-intelligence/51Degrees-LiteV41.ipi' = '51Degrees-LiteIpiV41.ipi'
}
# The paid Device Detection file, as the integration tests use it.
$PaidDataFile = 'TAC-HashV41.hash'

# The web server the examples pass requests to listens on BackendPort, and
# Varnish with each example on a port of its own from FirstVarnishPort.
$BackendPort = 8080
$FirstVarnishPort = 8100
# How long Varnish has to answer an example's first request. Varnish Cache
# 9.0 takes 60 seconds to stop once it has served a request, with any VCL,
# so each example has its own port, they all stop together at the end, and
# they have longer than that to do it.
$AnswerWaitSeconds = 30
$StopWaitSeconds = 120

# The request examples/curl/README.md gives, and what the curl example
# answers to it on the free files.
$RequestHeaders = @(
    'X-Real-IP: 212.58.224.22'
    'User-Agent: Mozilla/5.0 (iPhone; CPU iPhone OS 7_1 like Mac OS X) AppleWebKit/537.51.2 (KHTML, like Gecko) Version/7.0 Mobile/11D167 Safari/9537.53'
)
$CurlExampleHeaders = @('x-is-mobile: True', 'x-asn: \"BBC\":1')

$Package = (Resolve-Path $Package).Path
$Assets = (Resolve-Path $Assets).Path
foreach ($name in @($FreeDataFiles.Values) + $PaidDataFile) {
    $file = Join-Path $Assets $name
    if (!(Test-Path -LiteralPath $file -PathType Leaf) -or (Get-Item -LiteralPath $file).Length -eq 0) {
        throw "$name is missing from $Assets, so the tests that read it would not run"
    }
}
$WorkFolder = (New-Item -ItemType Directory -Force $WorkFolder).FullName
if (Get-ChildItem $WorkFolder) {
    throw "$WorkFolder is not empty"
}
$ResultsFolder = (New-Item -ItemType Directory -Force $ResultsFolder).FullName

# Unpacks the tarball into a folder of its own, with the free data files
# where its build looks for them.
function New-Build ([string]$Name) {
    $build = (New-Item -ItemType Directory -Path (Join-Path $WorkFolder $Name)).FullName
    tar xzf $Package --strip-components=1 -C $build
    foreach ($entry in $FreeDataFiles.GetEnumerator()) {
        $path = Join-Path $build $entry.Key
        New-Item -ItemType Directory -Force (Split-Path $path) | Out-Null
        New-Item -ItemType SymbolicLink -Path $path -Target (Join-Path $Assets $entry.Value) | Out-Null
    }
    $build
}

# Runs make check in the test build with run-vtc-tests.ps1, which writes the
# JUnit file, and gives back the result of each test, by its path in the
# tarball.
function Invoke-Tests ([string]$Name, [string[]]$MakeArguments = @()) {
    # A failing test makes make exit with an error, which must not stop the
    # run before every test's result is known.
    $PSNativeCommandUseErrorActionPreference = $false
    Write-Host "`nmake check with the $Name data files"
    $output = & $PSScriptRoot/run-vtc-tests.ps1 -BuildPath $script:TestBuild `
        -SuiteName "published-$Name" -ResultsFile "$ResultsFolder/$Name.xml" `
        -MakeArguments $MakeArguments
    $exit = $LASTEXITCODE
    $output | ForEach-Object { Write-Host $_ }
    $results = [ordered]@{}
    foreach ($line in $output) {
        if ("$line" -match '^#\s+top\s+TEST\s+(\S+)\s+(passed|FAILED|skipped)\s+\(') {
            $results[($Matches[1] -replace '^(\.\.?/)+', '')] = $Matches[2]
        }
    }
    @{ Exit = $exit; Results = $results }
}

Write-Host "Testing $Package"
$problems = [System.Collections.Generic.List[string]]::new()

# The test build, and make check on each set of data files.
$script:TestBuild = New-Build 'test'
Push-Location $script:TestBuild
try {
    ./configure --with-config=test
    make
} finally {
    Pop-Location
}
$runs = [ordered]@{
    free = Invoke-Tests -Name free
    paid = Invoke-Tests -Name paid -MakeArguments "_51DEGREES_DD_PATH=$Assets/$PaidDataFile"
}

$exampleTests = @(Get-ChildItem "$script:TestBuild/tests/examples" -Filter *.vtc |
    ForEach-Object { "tests/examples/$($_.Name)" } | Sort-Object)
$allTests = @($runs.Values | ForEach-Object { $_.Results.Keys }) + $exampleTests |
    Sort-Object -Unique
Write-Host "`nTest results, free and paid data files"
foreach ($test in $allTests) {
    $free = $runs.free.Results[$test] ?? 'not run'
    $paid = $runs.paid.Results[$test] ?? 'not run'
    Write-Host ("  {0,-8} {1,-8} {2}" -f $free, $paid, $test)
    if ($free -eq 'FAILED' -or $paid -eq 'FAILED') {
        $problems.Add("$test failed")
    } elseif ($free -ne 'passed' -and $paid -ne 'passed') {
        $problems.Add("$test passed on neither set of data files")
    }
}
foreach ($run in $runs.GetEnumerator()) {
    $values = @($run.Value.Results.Values)
    Write-Host ("make check with the {0} data files: {1} passed, {2} failed, {3} skipped" -f $run.Key,
        @($values | Where-Object { $_ -eq 'passed' }).Count,
        @($values | Where-Object { $_ -eq 'FAILED' }).Count,
        @($values | Where-Object { $_ -eq 'skipped' }).Count)
    if ($run.Value.Exit -ne 0) {
        $problems.Add("make check with the $($run.Key) data files exited with $($run.Value.Exit)")
    }
}
$examplesPassed = @($exampleTests | Where-Object {
    $runs.free.Results[$_] -eq 'passed' -or $runs.paid.Results[$_] -eq 'passed' }).Count
Write-Host "Example tests: $examplesPassed of $($exampleTests.Count) passed on at least one set of data files"

# The release build, installed with make install, and each example started
# with the modules from where they were installed.
Write-Host "`nBuilding and installing the release version"
$install = New-Build 'install'
Push-Location $install
try {
    ./configure
    make
    sudo make install
    make examples-run "_51DEGREES_EXAMPLE_PORT=$BackendPort"
} finally {
    Pop-Location
}
$daemon = (Select-String -Path "$install/Makefile" -Pattern '^VARNISHD = (.+)$').Matches[0].Groups[1].Value.Trim()
& $daemon -V

$empty = New-Item -ItemType Directory -Path (Join-Path $WorkFolder 'backend')
$backend = Start-Process python3 -PassThru -ArgumentList '-m', 'http.server',
    "$BackendPort", '--bind', '127.0.0.1', '--directory', $empty.FullName
$examples = @(Get-ChildItem "$install/examples-run" -Recurse -Filter *.vcl | Sort-Object FullName)
$answered = 0
$started = [System.Collections.Generic.List[object]]::new()
try {
    for ($i = 0; $i -lt $examples.Count; $i++) {
        $vcl = $examples[$i]
        $port = $FirstVarnishPort + $i
        $example = [IO.Path]::GetRelativePath("$install/examples-run", $vcl.FullName)
        $instance = Join-Path $WorkFolder ("varnish-" + ($example -replace '[/.]', '-'))
        $headers = "$instance.headers"
        Write-Host "`n$example"
        try {
            # No vmod_path, so Varnish loads the modules make install wrote.
            & $daemon -n $instance -P "$instance.pid" -a "127.0.0.1:$port" -f $vcl.FullName
            # Varnish locks its pid file, which .NET will not read past, so
            # cat reads it.
            $started.Add(@{ Example = $example; Id = [int](/usr/bin/cat "$instance.pid") })
            $curlArguments = @('-sS', '-o', '/dev/null', '-D', $headers, '-w', '%{http_code}',
                '--retry', $AnswerWaitSeconds, '--retry-delay', '1', '--retry-connrefused')
            foreach ($header in $RequestHeaders) { $curlArguments += '-H', $header }
            $status = curl @curlArguments "http://127.0.0.1:$port/"
            Get-Content $headers | ForEach-Object { Write-Host "  $_" }
            if ($status -ne '200') {
                throw "answered $status"
            }
            if ($example -eq 'curl/default.vcl') {
                $text = Get-Content -Raw $headers
                foreach ($expected in $CurlExampleHeaders) {
                    if (!$text.Contains($expected, [StringComparison]::OrdinalIgnoreCase)) {
                        throw "did not answer with $expected"
                    }
                }
            }
            $answered++
        } catch {
            $problems.Add("$example with the installed modules: $($_.Exception.Message)")
        }
    }
} finally {
    # SIGTERM, so each manager stops its child process before it exits.
    foreach ($instance in $started) {
        try { sh -c "kill $($instance.Id) 2>/dev/null" } catch { }
    }
    $deadline = (Get-Date).AddSeconds($StopWaitSeconds)
    while (@($started | Where-Object { Get-Process -Id $_.Id -ErrorAction SilentlyContinue }).Count -and
        (Get-Date) -lt $deadline) {
        Start-Sleep -Seconds 1
    }
    foreach ($instance in $started) {
        if (Get-Process -Id $instance.Id -ErrorAction SilentlyContinue) {
            $problems.Add("$($instance.Example) with the installed modules did not stop within $StopWaitSeconds s")
        }
    }
    Stop-Process -InputObject $backend -ErrorAction SilentlyContinue
}
Write-Host "`nExamples with the installed modules: $answered of $($examples.Count) answered"
if ($examples.Count -eq 0) {
    $problems.Add("make examples-run wrote no examples")
}

Write-Host ""
if ($problems.Count) {
    $problems | ForEach-Object { Write-Host "::error::$_" }
    exit 1
}
Write-Host "Every example test and example passed against $(Split-Path -Leaf $Package)"
