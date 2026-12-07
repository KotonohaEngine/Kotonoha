param(
    [string]$MsysRoot = "C:\msys64",
    [string]$OutputDirectory = (Join-Path $PSScriptRoot "..\..\out\build\windows-x86-legacy-mingw\xp-runtime")
)

$ErrorActionPreference = "Stop"

$revision = "38da246f8b5ba7bf4a8c7f01fca63febd2de53a1"
$buildRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot "..\..\out\build\windows-x86-legacy-mingw"))
$sourceRoot = Join-Path $buildRoot "winpthreads-source"
$checkout = Join-Path $sourceRoot "mingw-w64"
$winpthreads = Join-Path $checkout "mingw-w64-libraries\winpthreads"
$build = Join-Path $checkout "mingw-w64-libraries\build-winxp"
$bash = Join-Path $MsysRoot "usr\bin\bash.exe"
$objdump = Join-Path $MsysRoot "mingw32\bin\objdump.exe"
$git = (Get-Command git.exe -ErrorAction Stop).Source

if (-not (Test-Path $bash) -or -not (Test-Path $objdump)) {
    throw "MSYS2 MinGW32 tools were not found under $MsysRoot."
}

New-Item -ItemType Directory -Path $sourceRoot -Force | Out-Null
if (-not (Test-Path (Join-Path $checkout ".git"))) {
    & $git clone --filter=blob:none --no-checkout `
        https://github.com/mingw-w64/mingw-w64.git $checkout
    if ($LASTEXITCODE -ne 0) {
        throw "Could not clone the mingw-w64 source repository."
    }
}

& $git -C $checkout fetch --depth 1 origin $revision
if ($LASTEXITCODE -ne 0) {
    throw "Could not fetch mingw-w64 revision $revision."
}
& $git -C $checkout sparse-checkout init --cone
if ($LASTEXITCODE -ne 0) {
    throw "Could not initialize the sparse source checkout."
}
& $git -C $checkout sparse-checkout set mingw-w64-libraries/winpthreads
if ($LASTEXITCODE -ne 0) {
    throw "Could not select the winpthreads source directory."
}
& $git -C $checkout checkout --detach FETCH_HEAD
if ($LASTEXITCODE -ne 0) {
    throw "Could not check out mingw-w64 revision $revision."
}

$sourceMsys = (& $bash -lc "cygpath -u '$($winpthreads -replace '\\','/')'").Trim()
$buildMsys = (& $bash -lc "cygpath -u '$($build -replace '\\','/')'").Trim()
if ($LASTEXITCODE -ne 0) {
    throw "Could not translate source paths for MSYS2."
}

$configure = "export PATH=/mingw32/bin:`$PATH; mkdir -p '$buildMsys'; cd '$buildMsys' && '$sourceMsys/configure' --host=i686-w64-mingw32 --prefix=/mingw32 --with-winnt=winxp --enable-shared --enable-static"
& $bash -lc $configure
if ($LASTEXITCODE -ne 0) {
    throw "Could not configure XP-target winpthreads."
}

& $bash -lc "export PATH=/mingw32/bin:`$PATH; cd '$buildMsys' && make -j14"
if ($LASTEXITCODE -ne 0) {
    throw "Could not build XP-target winpthreads."
}

$dll = Join-Path $build ".libs\libwinpthread-1.dll"
if (-not (Test-Path $dll)) {
    throw "The XP-target winpthreads DLL was not produced."
}
$imports = & $objdump -p $dll
if ($LASTEXITCODE -ne 0 -or $imports -match "GetTickCount64") {
    throw "The produced winpthreads DLL imports GetTickCount64 or could not be inspected."
}
if (-not ($imports -match "MajorSubsystemVersion\s+5") -or
    -not ($imports -match "MinorSubsystemVersion\s+1")) {
    throw "The produced winpthreads DLL does not declare Windows 5.1."
}

New-Item -ItemType Directory -Path $OutputDirectory -Force | Out-Null
Copy-Item -LiteralPath $dll `
    -Destination (Join-Path $OutputDirectory "libwinpthread-1.dll") -Force
Write-Output "XP-compatible winpthreads runtime installed at $OutputDirectory"
