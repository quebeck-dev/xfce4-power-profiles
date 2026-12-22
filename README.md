# xfce4-power-profiles

XFCE panel plugin that shows the current power profile and lets you switch it.

The panel button is a colored lightning-bolt icon:

- Power Saver is red
- Balanced is green
- Performance is gold

Left-click cycles the profile. Right-click opens the profile list together with the usual panel actions (Move, Remove, and the Panel submenu). The same menu has a **Show abbreviation** option. When that is on, the button also shows `Sav`, `Bal`, or `Per`.

This plugin talks to `power-profiles-daemon` over D-Bus (`net.hadess.PowerProfiles`).

## Screenshots

The panel button, with the abbreviation shown:

![Power profile button on the XFCE panel](screenshots/panel.png)

Power Saver, Balanced, and Performance:

![Sav, Bal, and Per profile buttons](screenshots/profiles.png)

Right-click opens the profile menu and the panel actions:

![Right-click menu for the power profiles plugin](screenshots/menu.png)

## Inspiration

This project was inspired by [AurelienDuval6/xfce4-power-profiles-plugin](https://github.com/AurelienDuval6/xfce4-power-profiles-plugin), an XFCE panel plugin for the same power profiles. That plugin uses a battery icon and a slider. This one is a separate implementation with a colored icon, click-to-cycle, and a right-click menu.

## Requirements

To use the plugin, the machine needs:

- XFCE 4.18 or later (panel plugin API 2.0)
- GTK 3
- `power-profiles-daemon`

A compiler and development packages are needed only when building from source. They are not needed to install the `.deb`.

## Install a Debian package

GitHub Actions builds `.deb` packages for Debian 12 and Debian 13 on amd64. Each version tag publishes a GitHub release with those packages attached. Download the package for your Debian release, then install it:

```bash
sudo apt install ./xfce4-power-profiles_0.1.0-1_amd64_trixie.deb
xfce4-panel -r
```

Use the `bookworm` package on Debian 12. `apt` installs the runtime dependencies, including `power-profiles-daemon` if it is missing. The package installs the plugin for every user. It does not add the button to the panel. Right-click the panel, choose **Panel → Add New Items**, and add **Power Profiles**.

If this plugin was previously installed under `~/.local`, remove that copy first so the panel does not load the older build:

```bash
make uninstall
```

## Build and install

Building from source needs a C compiler, `pkg-config`, GTK 3 development files, and the XFCE panel development files. On Debian or Ubuntu:

```bash
sudo apt install build-essential pkg-config libgtk-3-dev libxfce4panel-2.0-dev
```

The default install is for the current user, under `~/.local`:

```bash
make
make install
xfce4-panel -r
```

Then right-click the panel, choose **Panel → Add New Items**, and add **Power Profiles**.

To remove the user install:

```bash
make uninstall
xfce4-panel -r
```

A Meson build is also included:

```bash
meson setup build
meson compile -C build
```

## Usage

- Left-click cycles Power Saver → Balanced → Performance.
- Right-click opens the profile menu and the panel actions.
- **Show abbreviation** adds `Sav`, `Bal`, or `Per` next to the icon. The choice is saved for that panel plugin.
