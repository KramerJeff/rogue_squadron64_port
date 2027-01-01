param([switch]$Install, [switch]$SkipNative, [switch]$PacingLog, [switch]$Release)

$ErrorActionPreference = "Stop"
$here = $PSScriptRoot
$root = (Resolve-Path "$here\..\..\..").Path
$out = Join-Path $root "build\rs64_app"
$sdl = Join-Path $root "build\sdl2\SDL2-2.30.12"
$sdk = if ($env:ANDROID_HOME) { $env:ANDROID_HOME } else { "$env:LOCALAPPDATA\Android\Sdk" }
if (-not $env:JAVA_HOME) { $env:JAVA_HOME = "C:\Program Files\Android\Android Studio\jbr" }
$java = "$env:JAVA_HOME\bin"
$tools = Get-ChildItem "$sdk\build-tools" | Sort-Object Name | Select-Object -Last 1 -ExpandProperty FullName
$platform = Get-ChildItem "$sdk\platforms" | Sort-Object Name | Select-Object -Last 1 -ExpandProperty FullName
$jar = "$platform\android.jar"
$libs = if ($PacingLog) { "$out\pacing" } else { $out }
if ($PacingLog -and $Release) { throw "a release never has the pacing log" }
$apk = if ($Release) { "$out\rs64-release.apk" } elseif ($PacingLog) { "$out\pacing\rs64-pacing.apk" } else { "$out\rs64.apk" }

$keystore = "$out\debug.keystore"
if ($Release -and -not (Test-Path $keystore)) { throw "no signing key at $keystore; copy the key that signed the earlier releases" }

function Invoke-Tool {
    param([string]$exe)
    $ErrorActionPreference = "Continue"
    & $exe @args 2>&1 | ForEach-Object { "$_" }
    if ($LASTEXITCODE -ne 0) { throw "$exe failed with exit $LASTEXITCODE" }
}

if (-not $SkipNative) {
    $wslHere = "/mnt/" + $here.Substring(0, 1).ToLower() + $here.Substring(2).Replace('\', '/')
    Invoke-Tool wsl.exe -d Ubuntu-24.04 bash "$wslHere/build_native.sh" $(if ($PacingLog) { "pacing" })
}
foreach ($lib in "librs64.so", "libSDL2.so") {
    if (-not (Test-Path "$libs\lib\arm64-v8a\$lib")) { throw "no $lib in $libs\lib\arm64-v8a; run without -SkipNative" }
}

$wslRoot = "/mnt/" + $root.Substring(0, 1).ToLower() + $root.Substring(2).Replace('\', '/')
$versionName, $versionCode = (Invoke-Tool wsl.exe -d Ubuntu-24.04 python3 -B "$wslRoot/tools/port/release.py" version) -split ' '

foreach ($dir in "classes", "dex", "res", "assets") {
    if (Test-Path "$out\$dir") { Remove-Item -Recurse -Force "$out\$dir" }
    New-Item -ItemType Directory -Force "$out\$dir" | Out-Null
}
Remove-Item -Force $apk, "$out\base.apk", "$out\unaligned.apk", "$out\aligned.apk" -ErrorAction SilentlyContinue

$res = "$here\res"
$localIcon = Join-Path $root "build\local_icon\icon.png"
if ($Release -and (Test-Path $localIcon)) { throw "$localIcon must not be in a release; move it away first" }
if (Test-Path $localIcon) {
    $res = "$out\res\src"
    New-Item -ItemType Directory -Force "$res\mipmap-xxxhdpi" | Out-Null
    Copy-Item $localIcon "$res\mipmap-xxxhdpi\ic_launcher.png"
    Write-Output "using the local icon $localIcon; do not share this APK"
}
Invoke-Tool "$tools\aapt2.exe" compile --dir $res -o "$out\res\res.zip"
Invoke-Tool wsl.exe -d Ubuntu-24.04 python3 -B "$wslRoot/tools/port/release.py" licences "$wslRoot/build/rs64_app/assets/licences.txt"
$linkOptions = @("--version-name", $versionName, "--version-code", $versionCode, "-A", "$out\assets")
if (-not $Release) { $linkOptions += "--debug-mode" }
Invoke-Tool "$tools\aapt2.exe" link -o "$out\base.apk" --manifest "$here\AndroidManifest.xml" -I $jar @linkOptions "$out\res\res.zip"
$sources = @(Get-ChildItem -Recurse "$here\src" -Filter *.java | Select-Object -ExpandProperty FullName)
$sources += Get-ChildItem -Recurse "$sdl\android-project\app\src\main\java\org\libsdl\app" -Filter *.java | Select-Object -ExpandProperty FullName
Invoke-Tool "$java\javac.exe" --release 17 -nowarn -classpath $jar -d "$out\classes" @sources
Invoke-Tool "$java\jar.exe" --create --no-manifest --file "$out\dex\classes.jar" -C "$out\classes" .
Invoke-Tool "$tools\d8.bat" --release --min-api 33 --lib $jar --output "$out\dex" "$out\dex\classes.jar"
Copy-Item "$out\base.apk" "$out\unaligned.apk"
Invoke-Tool "$java\jar.exe" --update --no-manifest --file "$out\unaligned.apk" -C "$out\dex" classes.dex
Invoke-Tool "$java\jar.exe" --update --no-manifest --no-compress --file "$out\unaligned.apk" -C $libs lib/arm64-v8a/librs64.so -C $libs lib/arm64-v8a/libSDL2.so
Invoke-Tool "$tools\zipalign.exe" -f -P 16 4 "$out\unaligned.apk" "$out\aligned.apk"

if (-not (Test-Path $keystore)) {
    Invoke-Tool "$java\keytool.exe" -genkeypair -keystore $keystore -storepass android -keypass android -alias rs64 -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=rs64 app debug"
}
Invoke-Tool "$tools\apksigner.bat" sign --ks $keystore --ks-pass pass:android --key-pass pass:android --out $apk "$out\aligned.apk"
Remove-Item -Force "$out\base.apk", "$out\unaligned.apk", "$out\aligned.apk"
Write-Output "built $apk"

if ($Install) {
    $adb = "$sdk\platform-tools\adb.exe"
    Invoke-Tool $adb install -r $apk
    Invoke-Tool $adb shell am start -n rs64.app/.GameActivity
}
