# Checks the names this repository's build, tests, examples and CI read or
# set. Each one 51Degrees defines starts _51DEGREES_, and the others are names
# another tool defines. Run it with Invoke-Pester ci/Names.Tests.ps1.

BeforeAll {
    $script:Repo = (Get-Item $PSScriptRoot/..).FullName
    $script:Ours = '^_51DEGREES_[A-Z0-9_]+$'

    # Names another tool defines, which the CI scripts read as that tool
    # requires.
    $script:ToolNames = @('PATH')

    # Names another tool defines, which a workflow's env blocks set for it.
    # gh reads its token from GH_TOKEN, and common-ci's fetch-assets action
    # decrypts the paid data files with CACHE_ENCRYPTION_KEY.
    $script:WorkflowToolNames = @('GH_TOKEN', 'CACHE_ENCRYPTION_KEY')

    # The names earlier releases read for make check's data files, each with
    # the name that replaced it. make check still reads them, after the new
    # name, and warns with the new name.
    $script:OldNames = [ordered]@{
        '51DEGREES_DD_PATH'  = '_51DEGREES_DD_PATH'
        '51DEGREES_IPI_PATH' = '_51DEGREES_IPI_PATH'
    }

    # The names earlier releases' performance test read. It still reads
    # them, after what replaced each, and warns when one is set.
    $script:OldPerformanceNames = @(
        'ENGINE', 'BUILD_PATH', 'DATA_FILE', 'EVIDENCE', 'AB', 'CONCURRENCY',
        'PASSES_PER_WORKER'
    )

    function Get-Text ([string]$Path) {
        Get-Content -Raw (Join-Path $script:Repo $Path)
    }

    function Get-Names ([string]$Path, [string]$Pattern) {
        [regex]::Matches((Get-Text $Path), $Pattern, 'Multiline') |
            ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique
    }

    function Get-Ast ([string]$Path) {
        $errors = $null
        $ast = [System.Management.Automation.Language.Parser]::ParseFile(
            (Join-Path $script:Repo $Path), [ref]$null, [ref]$errors)
        $errors | Should -BeNullOrEmpty
        $ast
    }

    $script:CiScripts = Get-ChildItem "$script:Repo/ci" -Filter *.ps1 |
        Where-Object Name -notlike '*.Tests.ps1' |
        ForEach-Object { "ci/$($_.Name)" }
}

Describe 'Names read and set' {
    It 'gives each tracked file only names that start with the underscore, and the earlier names' {
        $found = git -C $script:Repo grep -I -n -E '(^|[^A-Za-z0-9_])[5]1DEGREES_' -- . ':!cxx'
        $other = foreach ($line in $found) {
            $names = [regex]::Matches($line, '(?<![A-Za-z0-9_])[5]1DEGREES_[A-Z0-9_]*') |
                ForEach-Object Value
            if (@($names | Where-Object { -not $script:OldNames.Contains($_) }).Count -gt 0) {
                $line
            }
        }
        $other | Should -BeNullOrEmpty
    }

    It 'reads each earlier name after its new name in <_>' -ForEach @(
        'Makefile.am', 'src/dd/Makefile.am', 'src/ipi/Makefile.am'
    ) {
        $text = Get-Text $_
        foreach ($old in $script:OldNames.Keys) {
            $new = $script:OldNames[$old]
            if ($text -cmatch ('\$\(' + [regex]::Escape($new) + '\)')) {
                $text | Should -Match ('\$\(or \$\(' + [regex]::Escape($new) +
                    '\),\$\(' + [regex]::Escape($old) + '\),')
            }
        }
    }

    It 'warns with the new name for each earlier name in data-files' {
        $text = Get-Text 'Makefile.am'
        foreach ($old in $script:OldNames.Keys) {
            $new = $script:OldNames[$old]
            $text | Should -Match ('\$\(call old_name_message,' + [regex]::Escape($old) +
                ',' + [regex]::Escape($new) + '\)')
        }
    }

    It 'reads the data files for make check from _51DEGREES_ names in <_>' -ForEach @(
        'Makefile.am', 'src/dd/Makefile.am', 'src/ipi/Makefile.am'
    ) {
        $names = @(Get-Names $_ '\$\(or \$\(([^)]+)\)')
        $names | Should -Not -BeNullOrEmpty
        $names | ForEach-Object { $_ | Should -Match $script:Ours }
    }

    It 'names both data files in the top Makefile.am' {
        $names = @(Get-Names 'Makefile.am' '\$\(or \$\(([^)]+)\)')
        $names | Should -Contain '_51DEGREES_DD_PATH'
        $names | Should -Contain '_51DEGREES_IPI_PATH'
    }

    It 'reads and sets only _51DEGREES_ and tool names in the CI scripts' {
        foreach ($script in $script:CiScripts) {
            # Both forms count, $env:NAME and the Env:NAME path.
            foreach ($name in @(Get-Names $script '(?i)\benv:([A-Za-z_][A-Za-z0-9_]*)')) {
                if ($name -notin $script:ToolNames) {
                    $name | Should -Match $script:Ours -Because "$script reads or sets it"
                }
            }
        }
    }

    It 'gives make only _51DEGREES_ names in the CI scripts' {
        $given = foreach ($script in $script:CiScripts) {
            $commands = (Get-Ast $script).FindAll({
                param($node)
                $node -is [System.Management.Automation.Language.CommandAst]
            }, $true)
            foreach ($command in $commands) {
                $elements = $command.CommandElements
                for ($i = 0; $i -lt $elements.Count - 1; $i++) {
                    if ($elements[$i] -is [System.Management.Automation.Language.CommandParameterAst] -and
                        $elements[$i].ParameterName -eq 'MakeArguments') {
                        $elements[$i + 1].FindAll({
                            param($node)
                            $node -is [System.Management.Automation.Language.StringConstantExpressionAst] -or
                            $node -is [System.Management.Automation.Language.ExpandableStringExpressionAst]
                        }, $true) | ForEach-Object { $_.Value }
                    }
                }
            }
        }
        $given | Should -Not -BeNullOrEmpty
        foreach ($argument in $given) {
            ($argument -split '=', 2)[0] | Should -Match $script:Ours
        }
    }

    It 'takes no key or address in ci/fetch-assets.ps1' {
        $ast = Get-Ast 'ci/fetch-assets.ps1'
        $declared = $ast.ParamBlock ? $ast.ParamBlock.Parameters.Count : 0
        $declared | Should -Be 0
        $passed = $ast.FindAll({
            param($node)
            $node -is [System.Management.Automation.Language.CommandParameterAst]
        }, $true) | ForEach-Object { $_.ParameterName }
        $passed | Should -Be @('Assets')
    }

    It 'reads only _51DEGREES_ names from the environment in the performance test' {
        # A name read with a default is one the caller may set, unless the
        # script gives it a value of its own first.
        $script = 'tests/performance/runPerf.sh'
        $own = @(Get-Names $script '^\s*([A-Za-z_][A-Za-z0-9_]*)=(?!"?\$\{\1:)')
        $names = @(Get-Names $script '\$\{([A-Za-z_][A-Za-z0-9_]*):[-?=+]' |
            Where-Object { $_ -cnotin $own -and $_ -cnotin $script:OldPerformanceNames })
        $names | Should -Not -BeNullOrEmpty
        $names | ForEach-Object { $_ | Should -Match $script:Ours }
    }

    It 'still reads the earlier names in the performance test, and warns of them' -Skip:(!$IsLinux) {
        $script = "$script:Repo/tests/performance/runPerf.sh"
        $text = Get-Text 'tests/performance/runPerf.sh'
        foreach ($name in $script:OldPerformanceNames) {
            $text | Should -Match ('\$\{' + $name + ':-')
        }
        # ENGINE with no arguments passes the argument check and warns. The
        # run then stops at the missing data file, before starting Varnish.
        $output = bash -c "cd '$TestDrive' && ENGINE=ipi BUILD_PATH='$TestDrive' '$script'" 2>&1 |
            Out-String
        $output | Should -Match 'Warning: ENGINE BUILD_PATH from an earlier release'
        $output | Should -Not -Match 'Usage:'
    }

    It 'stops the performance test when the data file is empty' -Skip:(!$IsLinux) {
        # An empty file under the licensed name is never measured. The run
        # stops before starting Varnish.
        $script = "$script:Repo/tests/performance/runPerf.sh"
        $empty = New-Item -ItemType File -Path (Join-Path $TestDrive 'TAC-HashV41.hash') -Force
        $output = bash -c "cd '$TestDrive' && _51DEGREES_DD_PATH='$($empty.FullName)' '$script' hash '$TestDrive'" 2>&1 |
            Out-String
        $LASTEXITCODE | Should -Be 1
        $output | Should -Match 'missing or empty'
    }

    It 'sends YAML evidence records for each engine in the performance test' {
        # The benchmark program takes a YAML evidence file with -E. Each
        # engine chooses its file in a SOURCE line.
        $text = Get-Text 'tests/performance/runPerf.sh'
        $options = @(Get-Names 'tests/performance/runPerf.sh' '^\s*SOURCE=\((-[A-Za-z]+) ')
        $options | Should -Be @('-E')
        [regex]::Matches($text, '(?m)^\s*SOURCE=\(').Count | Should -Be 2
        $text | Should -Not -Match '\.csv'
        $text | Should -Match 'ip-intelligence/evidence\.yml'
    }

    It 'stops the performance test when the evidence file is empty' {
        Get-Text 'tests/performance/runPerf.sh' | Should -Match '\[ ! -s "\$\{SOURCE\[1\]\}" \]'
    }

    It 'takes the engine and the build folder of the performance test as arguments' -Skip:(!$IsLinux) {
        $output = bash "$script:Repo/tests/performance/runPerf.sh" 2>&1 | Out-String
        $LASTEXITCODE | Should -Be 2
        $output | Should -Match 'Usage: .*runPerf\.sh hash\|ipi '
    }

    It 'names the page for the browser test in _51DEGREES_EXAMPLE_URL' {
        # The shared browser test suite reads the page's address from this
        # name. The script clears it again when the tests end.
        $text = Get-Text 'ci/run-integration-tests.ps1'
        $text | Should -Match '(?m)^\s*\$env:_51DEGREES_EXAMPLE_URL = "http://localhost:8889/index\.html"'
        $text | Should -Match 'Remove-Item Env:_51DEGREES_EXAMPLE_URL\b'
    }

    It 'keeps no browser test of its own' {
        git -C $script:Repo ls-files tests/examples/jsExample | Should -BeNullOrEmpty
        $text = Get-Text 'ci/run-integration-tests.ps1'
        $text | Should -Match 'TestCategory=ModuleJavaScript'
        $text | Should -Not -Match 'WEBDRIVER'
    }

    It 'names the secrets CI needs with _51DEGREES_ in ci/README.md, apart from shared tool secrets' {
        $names = @(Get-Names 'ci/README.md' '^\* `([^`]+)` - ')
        $names | Should -Not -BeNullOrEmpty
        # Apart from a secret a shared workflow tool reads by its own name.
        $names | Where-Object { $_ -cnotin $script:WorkflowToolNames } |
            ForEach-Object { $_ | Should -Match $script:Ours }
    }

    It 'gives the Docker example only _51DEGREES_ build arguments' {
        $names = @(Get-Names 'examples/curl/Dockerfile' '^ARG\s+([A-Za-z_][A-Za-z0-9_]*)')
        $names | Should -Not -BeNullOrEmpty
        $names | ForEach-Object { $_ | Should -Match $script:Ours }

        $documented = @(Get-Names 'examples/curl/README.md' '--build-arg\s+([A-Za-z_][A-Za-z0-9_]*)=') +
            @(Get-Names '.github/workflows/docker-example.yml' '--build-arg\s+"?([A-Za-z_][A-Za-z0-9_]*)=')
        $documented | Should -Not -BeNullOrEmpty
        $documented | ForEach-Object { $_ | Should -BeIn $names }
    }

    It 'sets only _51DEGREES_ and tool names in the env blocks of <_.Name>' -ForEach @(
        Get-ChildItem "$PSScriptRoot/../.github/workflows" -Filter *.yml
    ) {
        # The keys one level under each env: line.
        $lines = Get-Content $_.FullName
        $names = for ($i = 0; $i -lt $lines.Count; $i++) {
            if ($lines[$i] -match '^(\s*)env:\s*$') {
                $indent = $Matches[1].Length
                $keyIndent = $null
                for ($j = $i + 1; $j -lt $lines.Count; $j++) {
                    if ($lines[$j] -match '^\s*(#.*)?$') { continue }
                    $lines[$j] -match '^(\s*)' | Out-Null
                    $lineIndent = $Matches[1].Length
                    if ($lineIndent -le $indent) { break }
                    $keyIndent ??= $lineIndent
                    if ($lineIndent -eq $keyIndent -and $lines[$j] -match '^\s*([A-Za-z_][A-Za-z0-9_]*):') {
                        $Matches[1]
                    }
                }
            }
        }
        $names | Where-Object { $_ -cnotin $script:WorkflowToolNames } |
            ForEach-Object { $_ | Should -Match $script:Ours }
    }
}
