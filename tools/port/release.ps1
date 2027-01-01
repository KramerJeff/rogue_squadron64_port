param([switch]$DryRun)

$ErrorActionPreference = "Stop"
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
$wslRoot = "/mnt/" + $root.Substring(0, 1).ToLower() + $root.Substring(2).Replace('\', '/')
$sdk = if ($env:ANDROID_HOME) { $env:ANDROID_HOME } else { "$env:LOCALAPPDATA\Android\Sdk" }
if (-not $env:JAVA_HOME) { $env:JAVA_HOME = "C:\Program Files\Android\Android Studio\jbr" }
$tools = Get-ChildItem "$sdk\build-tools" | Sort-Object Name | Select-Object -Last 1 -ExpandProperty FullName

function Invoke-Tool {
    param([string]$exe)
    $ErrorActionPreference = "Continue"
    & $exe @args 2>&1 | ForEach-Object { "$_" }
    if ($LASTEXITCODE -ne 0) { throw "$exe failed with exit $LASTEXITCODE" }
}

function Invoke-Linux {
    param([string]$command)
    Invoke-Tool wsl.exe -d Ubuntu-24.04 --cd $wslRoot bash -c $command
}

function Assert-Ready {
    param([bool]$ok, [string]$problem)
    if ($ok) { return }
    if (-not $DryRun) { throw $problem }
    Write-Warning "$problem (only a dry run, so going on)"
}

$version = ((Invoke-Linux "python3 -B tools/port/release.py version") -split ' ')[0]
$tag = "v$version"
$out = Join-Path $root "build\release\$version"
$wslOut = "build/release/$version"
Write-Output "releasing $tag"

Invoke-Tool git -C $root fetch --tags origin
$head = Invoke-Tool git -C $root rev-parse HEAD
Assert-Ready ((Invoke-Tool git -C $root branch --show-current) -eq "master") "releases are made from master"
Assert-Ready (-not (Invoke-Tool git -C $root status --porcelain)) "there are changes that are not committed"
Assert-Ready ($head -eq (Invoke-Tool git -C $root rev-parse origin/master)) "this master is not the one on GitHub"
Assert-Ready (-not (Invoke-Tool git -C $root tag --list $tag)) "$tag is already released; raise the number in port/version.txt"
$releases = Invoke-Tool gh release list --repo KramerJeff/rogue_squadron64_port --limit 200 --json tagName --jq ".[].tagName"
Assert-Ready ($releases -notcontains $tag) "GitHub already has a release or draft for $tag"
foreach ($need in "rogue_squadron.z64", "build\rs64_app\debug.keystore", "build\angle\files\libEGL.dll", "build\sdl2\SDL2-2.30.12\LICENSE.txt") {
    if (-not (Test-Path (Join-Path $root $need))) { throw "$need is missing; see docs/port/releasing.md" }
}
if (Test-Path (Join-Path $root "build\local_icon\icon.png")) { throw "build\local_icon\icon.png must not be in a release; move it away first" }

Invoke-Linux "CC=clang cmake -S port -B build/native -G Ninja && cmake --build build/native"
Invoke-Linux "cmake -S port -B build/windows -G Ninja -DCMAKE_TOOLCHAIN_FILE=$wslRoot/port/cmake/windows.toolchain.cmake -DRS64_ANGLE_DIR=$wslRoot/build/angle/files && cmake --build build/windows"
Invoke-Tool powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$root\port\android\app\build.ps1" -Release
Invoke-Linux "ctest --test-dir build/native -j4 --output-on-failure"
Invoke-Linux "ctest --test-dir build/windows --output-on-failure"

if (Test-Path $out) { Remove-Item -Recurse -Force $out }
New-Item -ItemType Directory -Force $out | Out-Null
$apk = "$out\RogueSquadron64-$version-android-arm64.apk"
$zip = "RogueSquadron64-$version-windows-x64.zip"
Copy-Item "$root\build\rs64_app\rs64-release.apk" $apk
Invoke-Linux "python3 -B tools/port/test_apk.py $wslOut/RogueSquadron64-$version-android-arm64.apk rogue_squadron.z64 --release"
$signed = (Invoke-Tool "$tools\apksigner.bat" verify --print-certs $apk) -join "`n"
$want = (Get-Content "$root\port\android\app\release_cert.txt" -TotalCount 1).Trim()
if (-not $signed.Contains($want)) { throw "the APK is not signed with the release key, so players could not update; expected certificate $want" }
Invoke-Linux "x86_64-w64-mingw32-strip -o $wslOut/game.exe build/windows/RogueSquadron64.exe"
Invoke-Linux "python3 -B tools/port/release.py windows $wslOut/game.exe /usr/share/doc/mingw-w64-common/copyright rogue_squadron.z64 $wslOut/$zip"
Remove-Item "$out\game.exe"
Invoke-Linux "python3 -B tools/port/release.py finish $wslOut"

if ($DryRun) {
    Write-Output "dry run: nothing was uploaded; the files are in $out"
    return
}
Invoke-Tool gh release create $tag --repo KramerJeff/rogue_squadron64_port --draft --target $head --title "Rogue Squadron 64 $version" --notes-file "$out\notes.md" --generate-notes $apk "$out\$zip" "$out\SHA256SUMS.txt"
Write-Output "the draft is on GitHub; read it, then press Publish"
