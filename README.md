# VirtuRun

Test your Android Studio app on a real phone without touching the phone.

VirtuRun runs in the system tray. When you press **Run** (or **Debug**) in Android Studio, the app opens in a VirtuRun window on a *virtual display* of the phone. The phone's own screen stays free, and Android Studio stays connected to the app (Stop button, debugger, logcat).

> Status: early, Linux first. Tested on Android 10 and Android 15 phones over USB. Windows is planned.

## Features

- Opens the app you run from Android Studio in its own window, with mouse as touch, scroll wheel, keyboard typing, Back / Home buttons and live window resizing (the phone's app re-lays out as you drag).
- Keeps Android Studio attached: the running app is moved to the virtual display instead of being restarted. If a phone does not support that, the app is restarted there instead.
- Asks once per app whether to open it in VirtuRun, and remembers the answer.
- **Open screen** shows the phone's virtual display without running anything, and the **Apps** button starts any installed app inside the window.
- Hides the phone's navigation bar, optional; adjustable DPI and window size.
- Checks for `adb` at start. If it is missing, the Devices tab shows the install command for your distribution, with Copy and Install buttons.
- Tray app: no window at start, click the tray icon to show or hide it. The session keeps running while the window is hidden.
- Uses its own copy of the scrcpy server and its own client (software H.264 decoding with FFmpeg), so no separate scrcpy window is needed. The scrcpy program can still be used as a fallback in Settings.

## Requirements

- Linux with a desktop that has a system tray (developed on KDE Plasma, Wayland)
- Qt 6.5 or newer (Core, Gui, Widgets, Quick, Network; QML modules QtQuick.Controls, Layouts and Shapes)
- FFmpeg libraries (`libavcodec`, `libavutil`, `libswscale`), CMake 3.21+, Ninja, a C++20 compiler, `pkg-config`
- `adb` (Android platform tools) on the PATH, or set its path in Settings
- An Android phone with USB debugging turned on (Android 10 or newer recommended)

Package names differ between distributions. For example:

```bash
# Arch / CachyOS
sudo pacman -S qt6-base qt6-declarative ffmpeg cmake ninja android-tools
# Fedora
sudo dnf install qt6-qtbase-devel qt6-qtdeclarative-devel ffmpeg-free-devel cmake ninja-build android-tools
```

## Build and run

```bash
git clone https://github.com/albertsalendah/VirtuRun.git
cd VirtuRun
cmake -S . -B build -G Ninja
cmake --build build
./build/virturun
```

The scrcpy server file is part of the repository (`resources/scrcpy-server`) and is built into the program.

## Install

```bash
sudo cmake --install build                 # into /usr/local
cmake --install build --prefix ~/.local    # or only for your user
```

On Arch, CachyOS and other Arch-based systems a package is easier to keep and to remove:

```bash
git clone https://github.com/albertsalendah/VirtuRun.git
cd VirtuRun/packaging/arch
makepkg -si
```

(`pacman -R virturun-git` removes it again.) Either way the install puts the program, the menu entry (`virturun.desktop`) and the icon in place. Settings has a switch to start VirtuRun when you log in.

## Use

1. Connect the phone over USB and accept the USB debugging prompt.
2. Start VirtuRun. It sits in the tray; click the tray icon to open the window. With a phone connected it shows the phone's home screen by itself (switch in Settings).
3. Press **Run** in Android Studio. The first time, VirtuRun asks whether to open this app in its viewer. The app then appears in the VirtuRun window.
4. Use the icon bar under the phone: Back, Home, reopen the tested app, Apps (search and start any app), Settings (the gear opens the settings panel on the right).

Without a cable (Android 11 or newer): in the phone's developer options turn on Wireless debugging, then `adb pair <ip:port>` (with the pairing code) and `adb connect <ip:port>`. The phone shows up in the Devices list as a network device. Expect a little more delay than over USB.

Mouse: left button = touch, right click = Back, middle click = Home, wheel = scroll. Typing sends text to the app.

## Updates

Settings → Updates shows the version (the Git commit) VirtuRun was built from. **Check for updates** asks GitHub once whether `main` is ahead. On Arch-based systems with `git`, `cmake` and `ninja` installed, **Update** downloads the `PKGBUILD` from this repository, builds the package in `~/.cache/VirtuRun/virturun/update` and installs it with `pacman -U` (a password dialog appears); then restart VirtuRun. On other systems the button opens this page. A switch can check at start; it is off by default, so VirtuRun uses the network only when you ask.

## How it works

VirtuRun pushes the scrcpy server to the phone, creates a virtual display and receives its H.264 video over an `adb reverse` tunnel. It decodes the video with FFmpeg and draws it in a Qt Quick window; mouse and keyboard input go back through scrcpy's control socket to the virtual display. It detects Android Studio's Run by reading the phone's activity-start log (`adb logcat`). For the details see `HANDOVER.md`.

## Limitations

- Linux only for now. Not HiDPI-aware yet; video is decoded in software.
- Some phones need a moment after Run: on newer Android versions the home screen of the virtual display shows for about a second before the app.
- Apps that open from the virtual display's own launcher (instead of the Apps button) open on the phone's screen. This is how Android treats secondary displays.

## License and credits

Apache License 2.0, see `LICENSE`. VirtuRun includes the scrcpy server by Genymobile and Romain Vimont (Apache 2.0, https://github.com/Genymobile/scrcpy) and Material Design icons by Google (Apache 2.0); see `NOTICE`.

VirtuRun is an independent project and is not affiliated with or endorsed by Genymobile, Google or Android.
