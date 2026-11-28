# c-sysinfo-fetch

A small [neofetch](https://github.com/dylanaraps/neofetch)-style tool written in C. It shows an ASCII logo next to a summary of your system. It is one source file with no dependencies beyond the C standard library and Linux system headers.

## Example output

```text
            .-/+oossssoo+/-               OS        : Ubuntu 24.04.1 LTS
        `:+ssssssssssssssssss+:`          Host      : my-laptop
      -+ssssssssssssssssssyyssss+-        Kernel    : 6.8.0-45-generic
    .ossssssssssssssssssdMMMNysssso.      Uptime    : 5 hours, 12 mins
   /ssssssssssshdmmNNmmyNMMMMhssssss/     Packages  : 1873 (dpkg), 12 (snap)
  +sssshhhyNMMNyhhyyyyhmNMMMNhssssss+     Shell     : bash 5.2.21
  ossyNMMMNyMMhsssssssssshmmmhssssssso    Resolution: 1920x1080
  ossyNMMMNyMMhsssssssssshmmmhssssssso    DE        : ubuntu:GNOME
  +sssshhhyNMMNyhhyyyyhdNMMMNhssssss+     WM        : Mutter
   /ssssssssssshdmNNNNmyNMMMMhssssss/     Terminal  : xterm-256color
    .ossssssssssssssssdMMMNysssso.        CPU       : Intel(R) Core(TM) i7-10750H CPU @ 2.60GHz
      -+sssssssssssssssyyyssss+-          GPU       : Intel Corporation CometLake-H GT2 [UHD Graphics]
        `:+ssssssssssssssssss+:`          GPU       : NVIDIA Corporation TU117M [GeForce GTX 1650 Mobile]
            .-/+oossssoo+/-               Memory    : 6120MiB / 15843MiB
```

*(Sample values from an Ubuntu laptop; other distros show Tux. In the terminal the logo is orange and the labels are green.)*

## Build and run

Requires Linux and a C99 compiler (`gcc` or `clang`).

```bash
git clone https://github.com/Himanshu-Koshti-lab/c-sysinfo-fetch.git
cd c-sysinfo-fetch
gcc -O2 -o c-sysinfo-fetch main.c
./c-sysinfo-fetch
```

Optional — install it for your user and show it whenever a terminal opens:

```bash
install -Dm755 c-sysinfo-fetch ~/.local/bin/c-sysinfo-fetch
echo 'c-sysinfo-fetch' >> ~/.bashrc
```

## What it shows and where each value comes from

| Field | Source | Needs |
|---|---|---|
| OS | `PRETTY_NAME` in `/etc/os-release` | — |
| Host | `gethostname()` | — |
| Kernel | `uname()` release | — |
| Uptime | `sysinfo()`, shown as days, hours, mins | — |
| Packages | dpkg (`/var/lib/dpkg/status`), pacman (`/var/lib/pacman/local`), apk (`/lib/apk/db/installed`), flatpak (system + user app dirs), plus `rpm -qa` and `snap list` when those are installed | — |
| Shell | name of `$SHELL` (or your passwd entry) + version from `<shell> --version` | — |
| Resolution | preferred mode of each connected display in `/sys/class/drm` (falls back to `xdpyinfo` on X11) | — |
| DE | `$XDG_CURRENT_DESKTOP` | — |
| WM | running process names in `/proc` matched against ~30 known WMs/compositors (Hyprland, Sway, KWin, Mutter, i3, …); falls back to `wmctrl -m` on X11 | — |
| Terminal | `$TERM_PROGRAM`, else `$TERM` | — |
| CPU | first `model name` in `/proc/cpuinfo` | — |
| GPU | every `VGA`, `3D` or `Display` controller from `lspci` (one line per GPU) | `lspci` (pciutils) |
| Memory | `MemTotal − MemAvailable` from `/proc/meminfo` (same "used" figure as `free`) | — |

If a field's source isn't available, the field is left out. External programs are run directly (not through a shell) with stderr silenced, so a missing tool never prints errors.

The logo is the Ubuntu logo on Ubuntu and Ubuntu-based distros (`ID` / `ID_LIKE` in `/etc/os-release`), and Tux everywhere else.

Colors are turned off automatically when the output is piped, or when [`NO_COLOR`](https://no-color.org) is set.

**Tested on:** Arch (Hyprland, Wayland, hybrid Intel + NVIDIA laptop), Ubuntu 24.04, Debian 12, Fedora 41, Alpine 3.20.

## Known limitations

- **Resolution is each display's preferred mode** as reported by the kernel. If you've set a different mode, it shows the preferred one instead, and scaling isn't reflected.
- **Terminal shows `$TERM`** (e.g. `xterm-256color`) unless your terminal sets `$TERM_PROGRAM`; it doesn't detect the terminal emulator's name.
- **Shells without `--version`** (e.g. dash, BusyBox `sh`) are shown without a version.
- **Package managers not covered:** Nix, Guix, Homebrew/Linuxbrew, Portage, xbps.
- **Linux only.** It relies on `/proc`, `/sys` and `sysinfo()`.

## License

Public domain ([The Unlicense](LICENSE)).
