param(
    [string]$VarnishVersion = "6.0.18",
    [string]$VinylVersion,
    # The major version of clang, from Ubuntu's own archive, that
    # build-project.ps1 builds the modules with in place of the default gcc.
    [string]$ClangVersion
)
$ErrorActionPreference = "Stop"
$PSNativeCommandUseErrorActionPreference = $true

# The package names carry the major version, so the same clang is installed
# each time. llvm has the symbolizer that turns the address sanitizer's
# reports into file names and lines, and libclang-rt has its runtime. The
# packages they only recommend, such as llvm's development files and clang's
# extra tools, are not needed. Leaving them out fetches about 49 MB on the
# runner in place of 110 MB.
if ($ClangVersion -and !(Get-Command "clang-$ClangVersion" -ErrorAction SilentlyContinue)) {
    Write-Output "Installing clang $ClangVersion"
    & $PSScriptRoot/invoke-apt-get.ps1 -Arguments update
    & $PSScriptRoot/invoke-apt-get.ps1 -Arguments @('install', '--no-install-recommends',
        "clang-$ClangVersion", "llvm-$ClangVersion", "libclang-rt-$ClangVersion-dev")
}
if ($ClangVersion) {
    & "clang-$ClangVersion" --version
}

# VinylVersion builds Vinyl Cache in place of Varnish Cache, as their 9.x
# releases are different code.
if ($VinylVersion) {
    $Project = "Vinyl Cache"
    $Version = $VinylVersion
    $Daemon = "vinyld"
    # Each version's source, with the SHA256 on its vinyl-cache.org release page.
    $Sources = @{
        "9.0.2" = "https://vinyl-cache.org/downloads/vinyl-cache-9.0.2.tgz", "7e483062985c67a9f2901fa20f713097c7001d697549f4467cbf8123eb6c69c7"
        "9.1.0" = "https://vinyl-cache.org/downloads/vinyl-cache-9.1.0.tgz", "3840a06dd0cd212fd1e3beeb8b086dbd7c35ca31cfe1962fe2586363a63410aa"
    }
} else {
    $Project = "Varnish"
    $Version = $VarnishVersion
    $Daemon = "varnishd"
    # Each version's source is a GitHub release, which shows the SHA256 of each
    # file.
    $Sources = @{
        "6.0.18" = "https://github.com/varnish/varnish/releases/download/varnish-6.0.18/varnish-6.0.18.tar.gz", "4c3008d71544e3d0edc2aadc4fbd8d962aad700582544248030da2860131e514"
        "9.0.4" = "https://github.com/varnish/varnish/releases/download/varnish-9.0.4/varnish-9.0.4.tar.gz", "766e91abf4d9ca7f00a88e105bc61109f1145983c09116db4228c9067fa2adc3"
        "9.1.0" = "https://github.com/varnish/varnish/releases/download/varnish-9.1.0/varnish-9.1.0.tar.gz", "fe615fa024c801d12928e7eea0e822ba93ab625a585841143c36ae02d5bcc37a"
    }
}

# The publish workflow can call this more than once in a job.
if ((Get-Command $Daemon -ErrorAction SilentlyContinue) -and
    ((& $Daemon -V 2>&1 | Out-String) -match "-$([regex]::Escape($Version)) ")) {
    Write-Output "$Project $Version is already installed"
    exit 0
}

if (!$Sources.ContainsKey($Version)) {
    throw "$Project $Version has no source in $PSCommandPath"
}
$Url, $Sha256 = $Sources[$Version]

# Version 2 of the regular expression library is used from 7.0, and Varnish
# Cache builds its test program with TLS support from 9.0.
$Major = ([version]$Version).Major
$Packages = "make", "automake", "autotools-dev", "autoconf-archive", "libtool",
    "pkg-config", "cpio", "libedit-dev", "libncurses-dev", "python3-docutils"
$Packages += $Major -ge 7 ? "libpcre2-dev" : "libpcre3-dev"
if (!$VinylVersion -and $Major -ge 9) {
    $Packages += "libssl-dev"
}

Write-Output "Installing the packages needed to build $Project $Version"
& $PSScriptRoot/invoke-apt-get.ps1 -Arguments update
& $PSScriptRoot/invoke-apt-get.ps1 -Arguments (@('install') + $Packages)

# curl's --retry covers only what its manual calls transient errors, "a
# timeout, an FTP 4xx response code or an HTTP 408, 429, 500, 502, 503 or 504
# response code". With --retry-all-errors, curl retries any failed attempt,
# a 404 included, up to DownloadAttempts attempts in all,
# DownloadRetryDelaySeconds apart. Each attempt has its own time limits, so
# one that stalls fails and is retried.
$DownloadAttempts = 10
$DownloadRetryDelaySeconds = 30
$DownloadConnectTimeoutSeconds = 30
$DownloadAttemptMaxSeconds = 300

$Source = New-Item -ItemType Directory -Force -Path ([IO.Path]::Combine([IO.Path]::GetTempPath(), "varnish-source"))
Push-Location $Source
try {
    Write-Output "Downloading $Project $Version from $Url"
    curl -fLsS --retry ($DownloadAttempts - 1) --retry-all-errors `
        --retry-delay $DownloadRetryDelaySeconds `
        --connect-timeout $DownloadConnectTimeoutSeconds `
        --max-time $DownloadAttemptMaxSeconds -o varnish.tgz $Url
    $Actual = (Get-FileHash -Algorithm SHA256 varnish.tgz).Hash
    if ($Actual -ne $Sha256) {
        throw "The download has SHA256 $Actual, where $Sha256 was published"
    }

    Write-Output "Building $Project $Version"
    New-Item -ItemType Directory -Path build | Out-Null
    tar xzf varnish.tgz --strip-components=1 -C build
    Push-Location build
    try {
        ./configure --without-jemalloc --with-sphinx-build=true
        make -j ([Environment]::ProcessorCount)
        sudo make install
        sudo ldconfig
    } finally {
        Pop-Location
    }
} finally {
    Pop-Location
    Remove-Item -Recurse -Force $Source
}

& $Daemon -V
