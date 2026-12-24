# Run on a trusted x64 Windows build host, not on end users' PCs.
# Produces a ZIP only after native startup and actual MIPS package qualification.
[CmdletBinding()]
param([string]$OutputDirectory = "", [string]$ScratchDirectory = "")
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"
Set-StrictMode -Version Latest
$root = Split-Path -Parent $PSScriptRoot
if (-not $OutputDirectory) { $OutputDirectory = Join-Path $root "dist" }
if (-not $ScratchDirectory) { $ScratchDirectory = Join-Path ([IO.Path]::GetTempPath()) ("cmclab-" + [Guid]::NewGuid().ToString("N")) }
$OutputDirectory = [IO.Path]::GetFullPath($OutputDirectory)
$ScratchDirectory = [IO.Path]::GetFullPath($ScratchDirectory)
if ($ScratchDirectory.IndexOfAny([char[]]@(39,96,36,13,10)) -ge 0) { throw "Choose a scratch directory without apostrophes, backticks or dollar signs." }
if (Test-Path $ScratchDirectory) { throw "Scratch must be a new directory: $ScratchDirectory" }
if (Test-Path (Join-Path $OutputDirectory "CMC-Lab")) { throw "Choose a new output directory; existing release will not be overwritten." }
if ([Environment]::Is64BitOperatingSystem -eq $false) { throw "Windows x64 build host required." }
New-Item -ItemType Directory -Force -Path $OutputDirectory,$ScratchDirectory | Out-Null
$stage = Join-Path $OutputDirectory "CMC-Lab"
$evidence = Join-Path $OutputDirectory "qualification"
New-Item -ItemType Directory -Path $stage,$evidence | Out-Null
function Run([string]$Program,[string[]]$Arguments) {
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Program exited $LASTEXITCODE" }
}
function Get-Checked([string]$Uri,[string]$Destination,[string]$Hash) {
    Invoke-WebRequest -UseBasicParsing -Uri $Uri -OutFile $Destination
    $actual = (Get-FileHash -Algorithm SHA256 -LiteralPath $Destination).Hash.ToLowerInvariant()
    if ($actual -ne $Hash.ToLowerInvariant()) { throw "SHA256 mismatch: $Destination" }
}
$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
if (!(Test-Path $vswhere)) { throw "Build host requires VS 2022 Desktop .NET and C++ Build Tools, including .NET Framework 4.7.2 targeting pack." }
$msbuild = @(& $vswhere -latest -products "*" -requires Microsoft.Component.MSBuild -find "MSBuild\**\Bin\MSBuild.exe") | Select-Object -First 1
if (!$msbuild) { throw "MSBuild not found" }
$pythonHost = (Get-Command python.exe -ErrorAction Stop).Source
$git = (Get-Command git.exe -ErrorAction Stop).Source
$cmake = (Get-Command cmake.exe -ErrorAction Stop).Source
$seven = Get-Command 7z.exe -ErrorAction SilentlyContinue
$sevenZip = if ($seven) { $seven.Source } else { Join-Path $env:ProgramFiles "7-Zip\7z.exe" }
if (!(Test-Path $sevenZip)) { throw "7-Zip build-host tool required" }
Push-Location $root
try { Run $pythonHost @("-B","-m","unittest","discover","-s","tests","-v") } finally { Pop-Location }
Write-Host "Compiling CMC Lab (.NET Framework 4.7.2, x64)"
Run $msbuild @((Join-Path $root "CMC-Lab.sln"),"/m","/p:Configuration=Release","/p:Platform=Any CPU","/t:Rebuild")
Copy-Item -LiteralPath (Join-Path $root "bin\CMC-Lab.exe") -Destination $stage
if (Test-Path (Join-Path $root "bin\CMC-Lab.exe.config")) { Copy-Item (Join-Path $root "bin\CMC-Lab.exe.config") $stage }
foreach ($item in @("cmclab.py","engine","registry","templates","sdk","examples","fallback","local_editor.py")) {
    Copy-Item -Recurse -LiteralPath (Join-Path $root $item) -Destination $stage
}
Get-ChildItem -LiteralPath $stage -Recurse -Directory -Filter "__pycache__" | Remove-Item -Recurse -Force
foreach ($dir in @("tools\python","tools\llvm\bin","tools\llvm\lib","tools\recomp","licenses\llvm","licenses\n64recomp","licenses\python")) {
    New-Item -ItemType Directory -Force -Path (Join-Path $stage $dir) | Out-Null
}
Write-Host "Obtaining verified LLVM 18.1.8 Windows distribution"
$llvmExe = Join-Path $ScratchDirectory "LLVM-18.1.8-win64.exe"
Get-Checked "https://github.com/llvm/llvm-project/releases/download/llvmorg-18.1.8/LLVM-18.1.8-win64.exe" $llvmExe "94af030060d88cc17e9f00ef1663ebdc1126b35e16bebdfa1e807984b70abd8f"
$llvmExtract = Join-Path $ScratchDirectory "llvm-extracted"
Run $sevenZip @("x","-y","-o$llvmExtract",$llvmExe)
$llvmBin = Join-Path $llvmExtract "bin"
$llvmDest = Join-Path $stage "tools\llvm\bin"
foreach ($name in @("clang.exe","llvm-nm.exe","llvm-symbolizer.exe")) {
    if (!(Test-Path (Join-Path $llvmBin $name))) { throw "LLVM archive lacks $name" }
    Copy-Item (Join-Path $llvmBin $name) $llvmDest
}
# LLD supports driver selection by executable name; prefer the publisher's ld.lld alias.
if (Test-Path (Join-Path $llvmBin "ld.lld.exe")) { Copy-Item (Join-Path $llvmBin "ld.lld.exe") $llvmDest }
elseif (Test-Path (Join-Path $llvmBin "lld.exe")) { Copy-Item (Join-Path $llvmBin "lld.exe") (Join-Path $llvmDest "ld.lld.exe") }
else { throw "LLVM archive lacks LLD" }
Get-ChildItem -LiteralPath $llvmBin -Filter "*.dll" -File | Copy-Item -Destination $llvmDest
Copy-Item -Recurse -LiteralPath (Join-Path $llvmExtract "lib\clang") -Destination (Join-Path $stage "tools\llvm\lib")
$llvmLicense = Get-ChildItem -LiteralPath $llvmExtract -File | Where-Object { $_.Name -match "^LICENSE" } | Select-Object -First 1
if ($llvmLicense) { Copy-Item $llvmLicense.FullName (Join-Path $stage "licenses\llvm") }
# The exact release-tag license files are included even if the installer only displays its license.
Copy-Item (Join-Path $PSScriptRoot "llvm-licenses\*") (Join-Path $stage "licenses\llvm")
if (!(Test-Path (Join-Path $stage "licenses\llvm\llvm-LICENSE.TXT"))) { throw "LLVM license missing" }
Write-Host "Obtaining Python 3.12.10 embedded runtime and verifying publisher Sigstore identity"
$pyZip = Join-Path $ScratchDirectory "python-3.12.10-embed-amd64.zip"
$pyUrl = "https://www.python.org/ftp/python/3.12.10/python-3.12.10-embed-amd64.zip"
Invoke-WebRequest -UseBasicParsing $pyUrl -OutFile $pyZip
Invoke-WebRequest -UseBasicParsing ($pyUrl + ".sigstore") -OutFile ($pyZip + ".sigstore")
$venv = Join-Path $ScratchDirectory "sigstore-venv"
Run $pythonHost @("-m","venv",$venv)
$verifyPython = Join-Path $venv "Scripts\python.exe"
Run $verifyPython @("-m","pip","install","--disable-pip-version-check","sigstore==3.6.1")
Run $verifyPython @("-m","sigstore","verify","identity","--bundle",($pyZip + ".sigstore"),"--cert-identity","thomas@python.org","--cert-oidc-issuer","https://accounts.google.com",$pyZip)
$pyDir = Join-Path $stage "tools\python"
Expand-Archive -LiteralPath $pyZip -DestinationPath $pyDir
@("python312.zip",".","..\..","..\..\sdk\DKR-R-Modding-SDK-2.1") | Set-Content -Encoding ASCII (Join-Path $pyDir "python312._pth")
Copy-Item (Join-Path $pyDir "LICENSE.txt") (Join-Path $stage "licenses\python")
Write-Host "Building exact DKR-R N64Recomp dependency"
$recomp = Join-Path $ScratchDirectory "N64Recomp"
$commit = "81213c1831fab2521a6a5459c67b63437d67e253"
Run $git @("clone","-c","core.autocrlf=false","--no-checkout","https://github.com/N64Recomp/N64Recomp.git",$recomp)
Run $git @("-C",$recomp,"checkout","--detach",$commit)
Run $git @("-C",$recomp,"submodule","update","--init","--recursive")
$patches = [ordered]@{
    "0001-fix-high-vram-entrypoint-comparison.patch" = "a3a60874019e1118453cfe9030b071ac22eb1fea41ea7b81b4a8d50e56bd3967"
    "0002-name-recomp-context-struct.patch" = "6cf31eebf6a5f0a9a31c2912f562f8ef977c0a43dfffd76531f3ceb94ae2bee7"
    "0003-null-statement-before-instruction-hooks.patch" = "f864ffd285ff4b09f2a3f4e453e5f0e5b2c39e345bc05dd88f47a46b01d3dac7"
}
foreach ($name in $patches.Keys) {
    $patch = Join-Path (Join-Path $PSScriptRoot "patches") $name
    if ((Get-FileHash -LiteralPath $patch -Algorithm SHA256).Hash.ToLowerInvariant() -ne $patches[$name]) { throw "Changed DKR-R patch: $name" }
    Run $git @("-C",$recomp,"apply","--check",$patch)
    Run $git @("-C",$recomp,"apply",$patch)
}
$recompBuild = Join-Path $ScratchDirectory "recomp-build"
Run $cmake @("-S",$recomp,"-B",$recompBuild,"-G","Visual Studio 17 2022","-A","x64","-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded","-DBUILD_SHARED_LIBS=OFF")
Run $cmake @("--build",$recompBuild,"--config","Release","--target","RecompModTool","--parallel")
Copy-Item (Join-Path $recompBuild "Release\RecompModTool.exe") (Join-Path $stage "tools\recomp")
# Retain licenses for the tool itself and its locked submodules, with relative paths.
$licenses = @(Get-ChildItem -LiteralPath $recomp -Recurse -File | Where-Object { $_.Name -match "^(LICENSE|COPYING|NOTICE|COPYRIGHT)(\.|$|-)" -and $_.FullName -notmatch "[\\/]\.git[\\/]" })
if ($licenses.Count -eq 0) { throw "N64Recomp license notices not found." }
foreach ($license in $licenses) {
    $rel = $license.FullName.Substring($recomp.Length+1)
    $dest = Join-Path (Join-Path $stage "licenses\n64recomp") $rel
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $dest) | Out-Null
    Copy-Item $license.FullName $dest
}
Copy-Item -Recurse (Join-Path $PSScriptRoot "patches") (Join-Path $stage "licenses\n64recomp")
# App-local Microsoft VC++ redistributable DLLs from the installed VS redist directory
# (never system32). LLVM may depend on these; include only the official CRT redist.
$vsInstall = @(& $vswhere -latest -products "*" -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath) | Select-Object -First 1
if (!$vsInstall) { throw "Visual C++ redistributable build-host source unavailable" }
$redistRoot = Join-Path $vsInstall "VC\Redist\MSVC"
$crt = @(Get-ChildItem -LiteralPath $redistRoot -Directory | Where-Object {$_.Name -match "^14\."} | Sort-Object { [version]$_.Name } -Descending | ForEach-Object { Join-Path $_.FullName "x64\Microsoft.VC143.CRT" } | Where-Object { Test-Path $_ }) | Select-Object -First 1
if (!$crt) { throw "Visual C++ x64 CRT redistributables not found" }
Get-ChildItem -LiteralPath $crt -File -Filter "*.dll" | Copy-Item -Destination $llvmDest
New-Item -ItemType Directory -Force -Path (Join-Path $stage "licenses\microsoft") | Out-Null
"Microsoft Visual C++ Redistributable runtime files from the installed Visual Studio 2022 redistributable directory. Microsoft software license terms apply; components are redistributed with the application." | Set-Content -Encoding UTF8 (Join-Path $stage "licenses\microsoft\NOTICE.txt")
Copy-Item (Join-Path $PSScriptRoot "PORTABLE-README.txt") (Join-Path $stage "README.txt")
$py = Join-Path $pyDir "python.exe"
Run $py @("-B",(Join-Path $PSScriptRoot "prepare_manifest.py"),$stage)
Write-Host "Qualifying actual cross compiler and all SDK templates"
Run $py @("-B",(Join-Path $PSScriptRoot "qualify.py"),$stage,$evidence)
Write-Host "Smoke-testing the compiled WPF executable"
$smokeReport = Join-Path $evidence "native-smoke.txt"
$exe = Join-Path $stage "CMC-Lab.exe"
$p = Start-Process -FilePath $exe -ArgumentList @("--smoke-test",('"{0}"' -f $smokeReport)) -WorkingDirectory $stage -PassThru
if (!$p.WaitForExit(180000)) { $p.Kill(); throw "Native smoke test timed out" }
if ($p.ExitCode -ne 0 -or !(Test-Path $smokeReport) -or !( (Get-Content -Raw $smokeReport).StartsWith("PASS:") )) { throw "Native smoke test did not pass; see qualification/native-smoke.txt" }
# Archive only genuine compiled release (not build host tools, sources or scratch).
Copy-Item (Join-Path $evidence "acceptance.json") (Join-Path $stage "BUILD-ACCEPTANCE.json")
Copy-Item $smokeReport $stage
$zip = Join-Path $OutputDirectory "CMC-Lab-Windows-x64.zip"
if (Test-Path $zip) { throw "Release ZIP already exists" }
Push-Location $OutputDirectory
try { Run $sevenZip @("a","-tzip","-mx=5",$zip,"CMC-Lab") } finally { Pop-Location }
(Get-FileHash $zip -Algorithm SHA256).Hash.ToLowerInvariant() + "  CMC-Lab-Windows-x64.zip" | Set-Content -Encoding ASCII ($zip+".sha256")
Write-Host "SUCCESS: $zip"
