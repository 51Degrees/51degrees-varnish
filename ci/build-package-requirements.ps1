param(
    [Parameter(Mandatory)][string]$RepoName,
    [Parameter(Mandatory)][string]$Version
)
$ErrorActionPreference = "Stop"
$PSNativeCommandUseErrorActionPreference = $true

# A warning stops 51Degrees' own builds. Until the shared workflows set this
# for every job, the build scripts set it.
if (!$env:_51DEGREES_WARNINGS_AS_ERRORS) {
    $env:_51DEGREES_WARNINGS_AS_ERRORS = 'true'
}

$output = New-Item -ItemType Directory -Force -Path package-files

Push-Location $RepoName
try {
    # GitHub's own source download leaves out submodules, so this tarball is
    # the one that builds without a clone.
    ./autogen.sh
    ./configure --with-config=test
    make
    make dist distdir="$RepoName-$Version"

    # make dist pipes tar into gzip, so it succeeds when tar leaves a file
    # out. The tarball is checked against the folder make distdir writes,
    # which is the one make dist packs.
    make distdir distdir="$RepoName-$Version"
    $expected = Get-ChildItem -Recurse -File "$RepoName-$Version" |
        ForEach-Object { [IO.Path]::GetRelativePath($PWD, $_.FullName) }
    Remove-Item -Recurse -Force "$RepoName-$Version"
    $packed = tar tzf "$RepoName-$Version.tar.gz"
    $missing = $expected | Where-Object { $_ -notin $packed }
    if ($missing) {
        throw "The tarball lacks $($missing -join ', ')"
    }
    Move-Item "$RepoName-$Version.tar.gz" $output
} finally {
    Pop-Location
}
