# VirtuRun: Handover

Supersedes every earlier handover (`HANDOVER.md` from 2026-12-08, `CONTEXT.md`). Read this first in the next session. Written 2026-12-11, after milestone 6.

## Goal
A desktop app (Qt6 C++/QML, Linux first, Windows later) for testing Android Studio apps without touching the phone. The phone only runs the app; the app is shown in VirtuRun's own window on a virtual display. Pressing Run (or Debug) in Android Studio opens the app in that window.

The app lives in the tray. No window at first start (a tray notification says it runs; a Settings switch turns that off). A tray click shows or hides the window. Closing the window never ends the session.

## Names, paths, repo
- Name: **VirtuRun**. Do not put "scrcpy" or "Android" in the product name (trademarks).
- Local path: `/mnt/MainData/AppProjects/VirtuRun/`
- GitHub: `https://github.com/albertsalendah/VirtuRun.git` (public, branch `main`). SSH works on the user's machine only; the Claude sandbox can clone public repos over https.
- License: Apache-2.0 (`LICENSE`); `NOTICE` credits Genymobile's scrcpy server and Google's Material icons.
- QSettings: organization `VirtuRun`, application `virturun` (`~/.config/VirtuRun/virturun.conf`). The old `ScrcpyAppTest` settings are not migrated. Cache: `~/.cache/VirtuRun/virturun/`.

## State
Everything below works and was tested on the two real phones. Last commit when this was written: `ea5585a`.

Milestone 5 (own scrcpy client inside the main window) is done:
1. `H264Decoder` + `ControlMessages.h` (moved out of the spike).
2. `ScrcpyConnection` (push, tunnel, server start, sockets, decode thread).
3. `VideoItem` (Qt Quick item: GPU texture, mouse, wheel, keys, bottom crop, throttled resize requests).
4. `ScrcpyManager` runs either the own client (default) or the scrcpy program (fallback setting); embedded server file; main window with phone page, bottom icon bar and a collapsible settings panel; Apps popup; Open screen; auto-open screen; keep Android Studio connected.

Milestone 6 (2026-12-11), all written but only built and tried by the user once he has the zip:
- The right-edge handle/arrow tab was removed; the gear in the bottom bar opens and closes the settings panel.
- `AdbChecker`: at startup `adb version` is run; if adb cannot be started, the Devices tab shows a notice with the install command for the distribution (from `/etc/os-release`: Arch family, Fedora, Debian/Ubuntu, openSUSE), a Copy button, an Install button through `pkexec`, and Check again. The tray notifies once at start. A new adb path in Settings applies at once (no restart).
- Arch package: `packaging/arch/PKGBUILD` (`virturun-git`, builds from GitHub `main`; `cd packaging/arch && makepkg -si`; remove with `pacman -R virturun-git`). A copy installed with `cmake --install` into `/usr/local` shadows it in PATH: remove that first with `sudo xargs rm < build/install_manifest.txt`.
- Packaging: `packaging/virturun.desktop`, icon `resources/icons/virturun.svg` (+ `virturun-256.png`, also built in as a Qt resource for the tray/window icon when running from the build folder), `install()` rules in CMake (`cmake --install build [--prefix ~/.local]`), `QGuiApplication::setDesktopFileName("virturun")`, Settings switch "Start VirtuRun when I log in".

Milestone 7 (2026-12-11): Settings → Updates. The commit hash is built in (`VIRTURUN_COMMIT` from `git rev-parse HEAD` at configure time; CMake re-runs when `.git/logs/HEAD` changes; "unknown" outside a checkout). `Updater`: Check = GitHub API `compare/<commit>...main` (identical / ahead / behind / diverged; 404 = this build is not on GitHub; unauthenticated limit 60 requests per hour per IP, a 403/429 is shown as "too many checks"). Update (Arch only: needs pacman, makepkg, pkexec, git): `pacman -T` for the build tools, downloads `packaging/arch/PKGBUILD` from raw.githubusercontent.com `main` into `~/.cache/VirtuRun/virturun/update`, `makepkg -f --noconfirm` with `PKGDEST=<dir>/out`, then `pkexec pacman -U --noconfirm <package>` (the `-debug-` package is skipped). The new package is whatever the PKGBUILD clones from GitHub `main`. Restart button: the installed `/usr/bin/virturun` after an update. Trust note: Update runs the PKGBUILD from the repository's `main`, so whoever can push there controls what gets installed. Tested in the sandbox with a local fake API server (all answers) and fake pacman/makepkg/pkexec (missing tools, failed build, cancelled password, success); then tried by the user on the real machine (2026-12-12): Check against the real GitHub API (up to date, then "1 new commit(s)" after a test commit), Update (build log shown, `pkexec` password dialog, package r21.99764f2-1 installed) and Restart (the new copy showed the new commit and "up to date"). The first update to a build without the button was done by hand with `makepkg -si` in `packaging/arch`. Not tried: Update when the build tools are missing or the password dialog is cancelled on the real machine (both tested with fakes), a non-Arch system.

## Source map (`src/`)
| File | Role |
|---|---|
| `main.cpp` | Wires everything. The frame path goes `ScrcpyManager::frame` -> `VideoItem::setFrame` directly (not through QML); input goes `VideoItem::message` -> `ScrcpyManager::sendControl`; `sizeRequested` -> `requestDisplaySize`; `viewerShown` -> tray shows the window. |
| `AdbClient` | One-shot async adb commands (`run`, `runOn`), callback skipped if the context object is gone. |
| `DeviceManager` | `adb track-devices` as change signal, `adb devices -l`, keeps one usable device selected (USB preferred; unauthorized/offline never). `withoutDuplicates` drops the `adb-<serial>-<id>._adb-tls-connect._tcp` entry that wireless pairing adds when the same phone is listed another way (USB serial, or an `ip:port` entry of the same model); it is kept when it is the only entry. |
| `LaunchWatcher` | `adb logcat ActivityTaskManager:I`; reports MAIN/LAUNCHER starts (what Android Studio does) and `act=android.intent.action.RUN` starts (what `flutter run` does: `am start -a android.intent.action.RUN -f 0x20000000 ... pkg/Activity`) from uid 2000 of third-party apps (`pm list packages -3`). `ignoreNextLaunch(package)` swallows launches we cause ourselves. |
| `LaunchPolicy` | Allow / Ignore / ask once per package, remembered (`rules/allowed`, `rules/ignored`, `prompt/popupWindow`). |
| `ScrcpyManager` | Session owner. Modes: own client (`ScrcpyConnection`) or `scrcpy` program. See "How a Run works". |
| `ScrcpyConnection` | `QThread`: push server, `adb reverse`, start server, accept video then control socket, read and decode, emit `frame`, `controlReady`, `displayCreated(id)`, `status`, `failed`. Reads the server's stdout itself (`pollServerOutput`) and prints it with the `virturun.scrcpy:` prefix. |
| `DisplayMover` | `am stack list` + `am display move-stack`: moves the running app onto the virtual display. |
| `SessionControls` | Back / Home / Open app / start any app. Own client: control messages. scrcpy program: `adb shell input -d <id>` / `am start --display`. |
| `AppLister` | Runs the server with `list_apps=true` (own remote jar `virturun-list.jar`), parses names and packages. User apps first, then system apps. |
| `VideoItem` | See above. Logical pixels, not HiDPI-aware yet. |
| `AppSettings` | All settings, exposed to QML. `startWithLogin` is not a QSettings key: it is the file `~/.config/autostart/virturun.desktop` (Exec = the running program). |
| `Updater` | Settings → Updates: built-in commit, GitHub compare check, Arch build-and-install (see Milestone 7), restart. |
| `AdbChecker` | `adb version` at start (`missing`), install command per distribution, `pkexec` install, Copy. |
| `TrayController`, `Uninstaller` | Tray (icon `virturun` from the theme, else the built-in PNG; click toggles show/hide; "Show window" always shows), uninstall with confirmation. |
| `H264Decoder`, `ControlMessages.h` | FFmpeg software decode (low delay, 1 thread); message builders. |

`qml/Main.qml`: banner for new apps (above everything), Apps popup rows with a letter tile (first letter of the name on a colour from the package name; real icons would need a helper on the phone, because the scrcpy server's `list_apps` has none), phone area (VideoItem + icon bar; its gear button opens and closes the panel), panel (tabs Devices / Apps / Settings), Apps popup. `qml/IconButton.qml`: Material icon path buttons (tooltips). `resources/scrcpy-server`: scrcpy 5.0.1 server, embedded as Qt resource `:/scrcpy/scrcpy-server`, unpacked to the cache folder for `adb push`. `spike/`: older test programs (`scrcpy-spike`, `scrcpy-viewer`, `scrcpy-conn-test`, `scrcpy-video-test`), built separately (`cmake -S . -B build -G Ninja` inside `spike/`). `scrcpy-viewer` is superseded and can be deleted once nobody needs it.

Settings keys: `updates/checkAtStart` (default off), `adb/path`, `scrcpy/path`, `scrcpy/dpi` (default 210), `scrcpy/width`, `scrcpy/height` (the phone view size, saved on every resize), `ui/startupNotification`, `viewer/ownClient`, `viewer/hideNavigationBar`, `viewer/autoOpenScreen`, `viewer/keepAttached` (all default on).

Debug output: `QT_LOGGING_RULES="virturun.scrcpy.debug=true" ./build/virturun`.

## How a Run works
1. Android Studio installs and starts the app on the phone's own screen. `LaunchWatcher` sees it; `LaunchPolicy` decides (asks once per package).
2. `ScrcpyManager::start`. If a session is already open on the same phone and **keepAttached** is on, the app is simply moved into it (no restart, window stays). Otherwise a new `ScrcpyConnection` starts: display size = saved view size (+ navigation bar crop = 48 dp at the dpi, 63 px at 210), `flex_display=true`, system decorations on.
3. keepAttached on (default): when the server reports `New display: ... (id=N)`, `DisplayMover` finds the app's stack (`am stack list`, retries about 3 s) and runs `am display move-stack <stack> <N>`. The process is never restarted, so Android Studio's Stop button, the debugger and logcat keep working. On failure (command missing, app never found) it falls back to `START_APP` with the `+` prefix (force-stop, restart on the display).
4. After a successful move: on Android 12+ (detected by the `RootTask id=` wording) it sends Home, then `START_APP <package>` (no `+`), then two `RESET_VIDEO`; on Android 10 it sends `START_APP` and `RESET_VIDEO` twice. Reason: see findings.
5. keepAttached off: `START_APP +<package>` at control-ready (old behaviour, Studio loses the process).
6. "Open screen" (or the auto-open switch) starts a screen-only session: the control socket sends Home, so the display's launcher shows. `package()` is empty then, Open app is disabled until a Run gives it an app (`packageChanged`).
7. Window size: `viewerStarting` makes the window phone-shaped (saved size + bar); the panel grows the window to the right by 420 px; if the picture and the item differ, `VideoItem` asks for a new display size (at most every 100 ms while dragging).

## Protocol cheat sheet (scrcpy v5.0.1, verified against the source tag)
- Server file: push to `/data/local/tmp/`, start with `adb shell CLASSPATH=<jar> app_process / com.genymobile.scrcpy.Server 5.0.1 scid=<8 hex> log_level=info audio=false clipboard_autosync=false new_display=WxH/DPI flex_display=true [vd_system_decorations=false]`. The version string must match the file exactly. Our remote files: `/data/local/tmp/virturun-server.jar` (session), `/data/local/tmp/virturun-list.jar` (app list). Never push over a jar a running server uses.
- Tunnel: `adb reverse localabstract:scrcpy_<scid> tcp:<port>`; client listens on 127.0.0.1; server connects video first, then control (audio off). `adb reverse --remove` afterwards.
- Video socket: 64-byte device name, 4-byte codec id (`h264`), then packets with a 12-byte big-endian header. Session packet: first bit set (w at bytes 4-7, h at 8-11). Media packet: `0x40` config (SPS/PPS, glue in front of the next packet), `0x20` key frame, lower 61 bits pts, size at 8-11. After `RESIZE_DISPLAY` the server sends a new session packet, config and key frame.
- Control messages (type byte first, big-endian): `0` key (14 bytes), `1` text, `2` touch (32 bytes; pointer id -1 for the mouse), `3` scroll (21 bytes), `4` back-or-screen-on, `16` start app (1-byte length + name; `+` prefix force-stops first, `?` searches by name), `17` reset video, `21` resize display (u16 w, u16 h). Input goes to the virtual display automatically.
- `list_apps=true` prints "List of apps:" then ` * Name<pad to 30> package` (system) / ` - ...` (user); names of 30 or more characters wrap and the package is on the next line. It needs no video connection.

## Findings (hard-won, keep)
- **swscale** does not write the alpha byte reliably and can write past the end of the buffer: padded buffer (+64) and force alpha to 255, or frames are see-through / the heap is corrupted.
- **The encoder only sends a frame when the picture changes.** Back on the app's root screen closes the app, leaving an empty display: send `RESET_VIDEO` 400 ms after a Back release (done in `ScrcpyManager::sendControl`). A quiet phone sends nothing for minutes: **never time out an idle stream** (a 60 s limit ended sessions; only a closed socket ends it).
- **Home needs system decorations** (the display's launcher). Apps started from that launcher open on the phone's own screen, not in the viewer; apps started with the server's `START_APP` (Apps button, Open app) open on the display.
- **Force-stop (`+`) kills the process Android Studio is attached to**: Stop button disappears, no debugging. That is why keepAttached moves the task instead.
- `am stack list` / `am display move-stack` work on Android 10 (Samsung) and Android 15 (Xiaomi). Output wording differs: `Stack id=` (10) vs `RootTask id=` (15); the task lines (` taskId=N: pkg/activity`) are the same. If the app already has a task on the target display the move is skipped. Right after Run the app may have no task yet: retry.
- **Android 15 only:** after the move the capture of the display stays black (or shows the display's home screen) until something changes on it. Home, then `START_APP <package>` fixes it (what a user does by hand); `RESET_VIDEO` alone and a bare bring-to-front do not.
- Wayland: an app can minimize its own window but cannot restore it, so the tray click hides/shows instead of minimizing.
- **QtQuick `RowLayout` reacts to a change of `visible` one step late** (items ended up at x=0 overlapping). Use explicit `Layout.preferredWidth/maximumWidth` (0 when hidden) and `clip: true` instead.
- A C++ type registered with `QML_ELEMENT` needs `target_include_directories(virturun PRIVATE src)`; the generated registration file includes the header by bare name.
- `QRect::moveCenter` with `width()/2` is off by one for even sizes (picture and touch offset by 1 px); compute the top-left explicitly.
- First window show is capped by Qt at 2/3 of the screen unless the size is set before `show()`.
- A CMake build directory remembers the project path: after renaming or moving the project, delete `build/` and `spike/build/`.

## Test devices
- Samsung SM-J720F, Android 10, serial `5200d4ca592f5539`: main test phone, touchscreen works.
- Xiaomi MI 5, Android 15, serial `b5d5abd4`: touchscreen is **broken** (non-touch tests only; the viewer can still touch through the mouse).
- Test app: Cafe Cashier, `com.albertsalendah.cafecashier` (first screen: PIN pad; Back from it closes the app).
- A stale Wi-Fi adb entry (`192.168.240.112:5555`, unauthorized) keeps reappearing: always pass `-s <serial>`. Android Studio's own "Running Devices" mirror can also show the virtual display.
- Dev machine: CachyOS (Arch, pacman), KDE Plasma on Wayland, Qt 6.12.1, CMake 4.5.1, Ninja, GCC 16, FFmpeg libs (libavcodec 63.24), scrcpy 5.0.1, **fish shell**.

## How we work (important)
- The user wants concise answers, one step (or a short related batch) at a time, and runs the commands and reports back before the next step. Explain why a step matters. Shape requirements through back-and-forth before building; give a clear recommendation and ask one question.
- **fish shell**: no heredocs (`<<`); long commands pasted get wrapped by the terminal. Use `printf`, `sed -i`, or deliver files in a zip. Loops: `for s in a b; cmd $s; end`.
- Updates come as **one zip with only the new and changed files**, each under a top-level `VirtuRun/` folder (extract into `/mnt/MainData/AppProjects`, overwrite). The standard command: `unzip -o ~/Downloads/<zip> -d /mnt/MainData/AppProjects && cd /mnt/MainData/AppProjects/VirtuRun && grep -c "<unique string>" <file> && cmake -S . -B build -G Ninja > /dev/null && cmake --build build 2>&1 | tail -n 3 && ./build/virturun`. Deliver whole files for substantial changes.
- **Never tell the user to commit before the build output has been seen** (once a commit with a non-compiling main app reached GitHub). When something fails, ask for the exact terminal output; `QT_LOGGING_RULES` debug and screenshots found most bugs.
- Memory/context documents: keep this file current at the end of a session.

## Sandbox facts and test methods (Claude's side)
- The sandbox resets between sessions and has no Qt until installed as root: `apt-get update && apt-get install -y qt6-base-dev qt6-declarative-dev qt6-declarative-dev-tools cmake ninja-build pkg-config ffmpeg libavcodec-dev libswscale-dev libavutil-dev zip` (Qt 6.4; for QML runtime also `qml6-module-qtquick qml6-module-qtquick-controls qml6-module-qtquick-templates qml6-module-qtquick-layouts qml6-module-qtquick-shapes qml6-module-qtquick-window qml6-module-qtqml-workerscript`). The project needs Qt 6.5 (`loadFromModule`), so the main app cannot be built there; test the classes in small harnesses instead. It can clone from GitHub: `git clone --depth 1 --branch v5.0.1 https://github.com/Genymobile/scrcpy.git` gives the protocol source (`server/src/main/java/com/genymobile/scrcpy/`, e.g. `Server.java`, `util/LogUtils.java`).
- **Fake phone** that worked for everything: a `fake_adb` bash script (strips `-s <serial>`, logs its arguments, `push` ok, `reverse` saves the port to a file, `shell am stack list` / `am display move-stack` / `list_apps=true` answer from text files, any other `shell` runs the fake server) plus a Python fake server (prints `New display: ... (id=7)`, connects the video then control socket to the saved port, sends device name + `h264`, a session packet, config and real H.264 packets cut from `ffmpeg -f lavfi -i testsrc=size=320x576:rate=15 -frames:v 12 -pix_fmt yuv420p -c:v libx264 -profile:v baseline -bf 0 -x264-params keyint=6:slices=1 -f h264`, then decodes and logs every control message). Harnesses link the real `ScrcpyManager`, `SessionControls`, `ScrcpyConnection`, `DisplayMover`, `AppLister`, `VideoItem` with a stub `DeviceManager` (only `selectedSerial()`), run with `QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software`, and check results through the fake logs and `QQuickWindow::grabWindow()` screenshots. The real `Main.qml` also loads this way with `QQmlPropertyMap` stubs for the other context objects.
- Everything that depends on the real phone (timing, capture, Android differences) is tested by the user.

## Open items (next session)
1. **Test milestone 6 on the real machine**: missing adb (`PATH=/nonexistent ./build/virturun`, or a wrong path in Settings), the Install button with a real `pkexec`, `cmake --install build --prefix ~/.local` and the menu entry/icon, the "Start when I log in" switch (log out and in). Windows later: bundle platform-tools (check Google's terms first), optional "Update adb"; the notice there only says to install the platform-tools.
2. **Packaging, still open**: README screenshot; other packages (RPM, AppImage; the PKGBUILD exists but was not yet tried on the real machine); AppStream metainfo; the autostart file points at the program that was running when the switch was turned on (turn it off and on again after moving the program).
3. **Edge tests**: done on 2026-12-11 and fine: app force-stopped then "Open the tested app again", USB unplug/replug, two phones plugged in, window resized to landscape (layout follows, touch exact). Wi-Fi works (Xiaomi, Android 15: `adb pair ip:port`, `adb connect ip:port`, unplug USB; a little lag, software decoding; the Samsung J720, Android 10, has no wireless adb: `adb tcpip` answers `error: closed`). `flutter run` detection (action RUN) was tested by simulating the launch with `adb shell am start -a android.intent.action.RUN -f 0x20000000 pkg/.Activity`, not with a real Flutter project. Not done: clock and date/time settings, Windows (and FFmpeg on Windows), a phone where `am display move-stack` fails (the fallback restart is untested on real hardware since the Xiaomi fix).
4. **Known gaps**: not HiDPI-aware (logical pixels); software decode only (measured 2026-12-11: a YouTube short on the phone costs about 7-8 % of one core, 0 % when the picture is still; vainfo shows the Intel UHD 630 can decode H.264, so VA-API is possible but was judged not worth the complexity; revisit if someone reports high CPU); `QTcpSocket::write` result only checked in `send()`; the 63 px crop assumes a 48 dp navigation bar (other phones may differ); a Run in the first second after the watcher starts is missed; `ignoreNextLaunch` can swallow a real launch within its 10 s window; on newer Android the nudge shows the display's home screen for about a second after Run; the old flash (app visible on the phone's screen before it moves) remains.
5. Once the move is trusted, consider removing the scrcpy-program mode and the `spike/` programs.
6. Earlier observation not explained: the server log printed "Starting app" twice on the same display in some sessions (probably Open app or a second launch; not investigated).
