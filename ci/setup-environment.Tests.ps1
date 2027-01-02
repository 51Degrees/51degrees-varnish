# Checks that setup-environment.ps1 retries a failed source download and
# checks the download's SHA256. Run it with
# Invoke-Pester ci/setup-environment.Tests.ps1.

BeforeAll {
    $script:Text = Get-Content -Raw (Join-Path $PSScriptRoot 'setup-environment.ps1')
}

Describe 'setup-environment.ps1' {
    It 'retries every failed download attempt, a 404 included' {
        $script:Text | Should -Match 'curl [^\r\n]*--retry-all-errors'
    }

    It 'ends an attempt that stalls' {
        $script:Text | Should -Match '--connect-timeout \$\w+'
        $script:Text | Should -Match '--max-time \$\w+'
    }

    It 'fails when the download does not have the published SHA256' {
        $script:Text | Should -Match 'Get-FileHash -Algorithm SHA256 varnish\.tgz'
        $script:Text | Should -Match 'if \(\$Actual -ne \$Sha256\) \{\s*throw'
    }
}
