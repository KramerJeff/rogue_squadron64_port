# Thor display probe

Milestone 0 of the port. The probe app in
`port/android/display_probe/` answers whether the Thor's bottom screen is a display of its own that a `Presentation`
can show on and that the same GL context can draw to, and how the two panels pace. Milestone 6 reads these values.

Build and run it with `port/android/display_probe/build.ps1 -Install`, then
`adb logcat -d -s ProbeActivity | findstr PROBE:`.

## Results

Run on 2026-12-14 on an AYN Thor (Android 13), awake and unlocked, with the system refresh-rate setting at 60 Hz
(`peak_refresh_rate` and `min_refresh_rate` both 60).

| Key | Value |
|---|---|
| displays | 2 (one presentation display besides the default) |
| display (default) | id 0, "Built-in Screen", 1920x1080, 60 Hz, rotation 1 |
| display (bottom) | id 4, "Screen-2", 1240x1080, 60 Hz, rotation 1 |
| presentation_shown | true |
| shared_context | true: one GLES 3 context drew a frame to a window surface on each screen |
| top_fps | 60.0 (swap-bound, 10 s) |
| bottom_fps | 60.1 (swap-bound, 10 s) |
| touch_bottom | true: a touch on the bottom screen reaches the `Presentation` |

Both panels also offer a 120 Hz mode (`dumpsys display`: 1080x1920 and 1080x1240 at 60 and 120 Hz); the system
setting holds them at 60. Run with the screen asleep or locked, the app gets no surfaces; the probe now waits for them.

## Verdict

Second-screen design holds: the bottom screen is its own display, a `Presentation` shows on it, one GL context draws
to both screens, and both pace at 60 Hz as the system is set.
