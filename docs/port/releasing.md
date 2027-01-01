# Releasing

How to put a new version of the game on GitHub for Android and Windows. One script builds and tests everything on this
PC and uploads a **draft**; nobody sees it until you press Publish.

## Once per PC

1. Set the builds up as in [`building.md`](building.md): Linux, Windows and Android, with the ROM at the repository root.
2. Fetch the libraries, in WSL: `bash tools/port/fetch_sdl2.sh` and `bash tools/port/fetch_angle.sh` (152 MB).
3. Sign in to GitHub with `gh auth login`.
4. Have the signing key at `build/rs64_app/debug.keystore`. **Keep a copy somewhere outside this PC.** If it is lost,
   Android refuses updates and players must uninstall, which deletes their saves. Never commit it. The script compares
   the app's certificate with `port/android/app/release_cert.txt`, so a wrong key stops the release.

## Each release

1. Raise the number in `port/version.txt` (like `0.6.1`; the last two parts go up to 99) and merge that to `master`.
2. Switch to `master`, pull, and run in PowerShell from the repository root:

   ```
   powershell -ExecutionPolicy Bypass -File tools\port\release.ps1
   ```

3. Open the draft on GitHub. GitHub writes the list of changes from the merged pull requests; shorten it. Publish.
   Publishing makes the tag.

`-DryRun` does everything except the upload, from any branch. The files are in `build/release/<version>/`.

The script stops when it is not on an up-to-date, clean `master`, when the version is already released, when the
private icon is in `build/local_icon/`, or when a test or check fails.

## What is in a release

| File | What |
|---|---|
| `RogueSquadron64-<version>-android-arm64.apk` | The app, not debuggable, signed with the key above |
| `RogueSquadron64-<version>-windows-x64.zip` | `RogueSquadron64.exe`, ANGLE's two DLLs, `README.txt` and the licences |
| `SHA256SUMS.txt` | Checksums of both |

`tools/port/release.py` packs the zip and the licences, and refuses a zip with any other file or with ROM bytes in it.
`tools/port/test_apk.py --release` does the same for the app.

The everyday app and the release have the same key and version number, so either installs over the other and the save
stays. `adb shell run-as` only works with the everyday one.

## The Windows program

`RogueSquadron64.exe` is the program for players; `rs64.exe` stays the command-line one for development and tests.
It asks for the ROM once and keeps a copy. Saves, settings and logs are in `%APPDATA%\Rogue Squadron 64`
(`RS64_DATA_DIR` picks another folder). Options after the program name go to the game, such as `--one-screen`. It is
not signed, so Windows may warn about an unknown publisher.
