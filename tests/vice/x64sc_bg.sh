#!/bin/sh
# Run x64sc for automated tests without bringing its window to the foreground.
#
# macOS: wrap x64sc in a background-only .app bundle (LSBackgroundOnly) and
# launch it with `open -g -n -W`, which never activates it and waits for it to
# exit. Minimising VICE itself is not usable here: a minimised window stops
# rendering, so -exitscreenshot captures a blank frame.
# Linux: run under xvfb-run when available (no host window at all).
#
# The automated runner also shrinks the VICE GTK window to 32x32 and moves it
# off-screen (-windowxpos/-windowypos -4000) so nothing pops over the desktop.
# GTK3/VICE 3.10 on macOS only has the quartz backend (no broadway), and a
# hidden or minimised window stops rendering (blank -exitscreenshot), but a
# tiny off-screen window still renders the full frame; the four flags are
# defaults and caller arguments can override them.
#
# All arguments are passed to x64sc unchanged. Set X64SC=/path/to/x64sc to
# override the emulator binary.
set -u
# Deterministic power-on start phase/RAM init (real hardware boot timing is
# repeatable); caller arguments follow and can override these defaults.
set -- +autostart-delay-random -raminitrandomchance 0 \
    -windowwidth 32 -windowheight 32 -windowxpos -4000 -windowypos -4000 \
    "$@"
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
X64SC_REAL=${X64SC:-x64sc}

case "$(uname -s)" in
Darwin)
    if command -v open >/dev/null 2>&1; then
        case "$X64SC_REAL" in
            /*) bin=$X64SC_REAL ;;
            */*) bin=$(cd "$(dirname "$X64SC_REAL")" 2>/dev/null && pwd)/$(basename "$X64SC_REAL") ;;
            *) bin=$(command -v "$X64SC_REAL" 2>/dev/null || true) ;;
        esac
        if [ -n "${bin:-}" ] && [ -x "$bin" ]; then
            app="$ROOT/build/vice/ViceHidden.app"
            mkdir -p "$app/Contents/MacOS"
            cat > "$app/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleExecutable</key><string>run</string>
  <key>CFBundleIdentifier</key><string>local.zoliky.vice-hidden</string>
  <key>CFBundleName</key><string>ViceHidden</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>LSBackgroundOnly</key><true/>
  <key>NSHighResolutionCapable</key><false/>
</dict>
</plist>
PLIST
            printf '%s\n' "$bin" > "$app/Contents/MacOS/x64sc-path"
            cat > "$app/Contents/MacOS/run" <<'RUNNER'
#!/bin/sh
bin=$(cat "$(dirname "$0")/x64sc-path") || exit 1
exec "$bin" "$@"
RUNNER
            chmod +x "$app/Contents/MacOS/run"
            exec open -g -n -W "$app" --args "$@"
        fi
    fi
    ;;
Linux)
    if command -v xvfb-run >/dev/null 2>&1; then
        exec xvfb-run -a "$X64SC_REAL" "$@"
    fi
    ;;
esac

exec "$X64SC_REAL" "$@"
