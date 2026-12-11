# Plasma Bigscreen Updater

**System Updates** is a small, native Fedora updater for Plasma Bigscreen. It opens fullscreen in a Bigscreen session and uses the shell's own Qt Quick controls, focus styling, and theme.

![System Updates on a TV with Download updates selected](docs/preview.png)

## Use it from the couch

1. Open **System Updates** from the Bigscreen launcher. It checks for updates when it opens.
2. Move with the directional pad and press **OK** to choose **Download updates**. You can also view the list of packages before downloading.
3. Choose **Restart and install**, then confirm when you're ready. Fedora installs the updates during the reboot. Use **Back** to return to the launcher and install later.

The app updates Fedora's installed RPM packages through PackageKit. Use Discover for Flatpak apps, firmware, and Fedora release upgrades. PackageKit and systemd handle the transaction and restart using the system's existing authorization rules. The app runs only when opened.

## Install on Fedora 45

From a terminal, install the x86-64 RPM, then launch **System Updates** from Bigscreen.

```sh
sudo dnf install https://github.com/vvilla-01/plasma-bigscreen-updater/releases/download/v1.0.1/plasma-bigscreen-updater-1.0.1-1.fc45.x86_64.rpm
```

## Build from source

In a Fedora Plasma Bigscreen installation, install the build dependencies and run CMake from the source directory.

```sh
sudo dnf install cmake gcc-c++ make qt6-qtbase-devel qt6-qtdeclarative-devel
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
cmake --install build --prefix "$HOME/.local"
```

The install places the executable in `~/.local/bin` and the launcher entry in `~/.local/share/applications`. The executable supports `--fullscreen` for launching fullscreen outside a Bigscreen session.

This is an independent project. The upstream [Plasma Bigscreen](https://plasma-bigscreen.org/) and [PackageKit offline update documentation](https://github.com/PackageKit/PackageKit/blob/main/docs/offline-updates.txt) describe the components it uses.

The source code is dedicated to the public domain under [The Unlicense](LICENSE).
