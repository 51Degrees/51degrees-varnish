# The checks that .github/workflows/check-pull-request.yml runs on every pull
# request, whichever files it changes.
#
# The tests of the CI scripts, which also check the names of the variables the
# repository reads.

# This sets no error preference, because the tests would inherit it.
$tests = New-PesterConfiguration
$tests.Run.Path = $PSScriptRoot
$tests.Run.Exit = $true
Invoke-Pester -Configuration $tests
