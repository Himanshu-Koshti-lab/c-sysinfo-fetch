# c-sysinfo-fetch

A small [neofetch](https://github.com/dylanaraps/neofetch)-style tool written in C. It shows an ASCII logo next to a summary of your system. It is one source file with no dependencies beyond the C standard library and Linux system headers.

## Example output

```text
            .-/+oossssoo+/-               OS        : Ubuntu 24.04.1 LTS
        `:+ssssssssssssssssss+:`          Host      : my-laptop
      -+ssssssssssssssssssyyssss+-        Kernel    : 6.8.0-45-generic
    .ossssssssssssssssssdMMMNysssso.      Uptime    : 5 hours, 12 mins
   /ssssssssssshdmmNNmmyNMMMMhssssss/     Packages  : 1873 (dpkg), 12 (snap)
  +sssshhhyNMMNyhhyyyyhmNMMMNhssssss+     Shell     : GNU bash, version 5.2.21(1)-release (x86_64-pc-linux-gnu)
  ossyNMMMNyMMhsssssssssshmmmhssssssso    Resolution: 1920x1080
  ossyNMMMNyMMhsssssssssshmmmhssssssso    DE        : ubuntu:GNOME
  +sssshhhyNMMNyhhyyyyhdNMMMNhssssss+     WM        : GNOME Shell
   /ssssssssssshdmNNNNmyNMMMMhssssss/     Terminal  : xterm-256color
    .ossssssssssssssssdMMMNysssso.        CPU       : Intel(R) Core(TM) i7-10750H CPU @ 2.60GHz
      -+sssssssssssssssyyyssss+-          GPU       : 00:02.0 VGA compatible controller: Intel Corporation ...
        `:+ssssssssssssssssss+:`          Memory    : 6120MiB / 15843MiB
            .-/+oossssoo+/-
```

*(Sample values. In the terminal the logo is orange and the labels are green.)*

## Build and run

Requires Linux and a C compiler (`gcc` or `clang`).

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
| Uptime | `sysinfo()` | — |
| Packages | `dpkg -l \| wc -l` and `snap list \| wc -l` | `dpkg`, `snap` |
| Shell | `bash --version` (falls back to `$SHELL`) | `bash` |
| Resolution | `xdpyinfo \| grep dimensions` | `xdpyinfo` (X11) |
| DE | `$XDG_CURRENT_DESKTOP` | — |
| WM | `wmctrl -m` | `wmctrl` (X11) |
| Terminal | `$TERM_PROGRAM`, else `$TERM` | — |
| CPU | first `model name` in `/proc/cpuinfo` | — |
| GPU | first `VGA` line of `lspci` | `lspci` (pciutils) |
| Memory | `sysinfo()` total and free RAM, in MiB | — |

If a field's source isn't available, the field is left out.

On Debian/Ubuntu you can install the optional tools with:

```bash
sudo apt install x11-utils wmctrl pciutils
```

## Known limitations

- **Built for Debian/Ubuntu on X11.**
  - The package count only covers `dpkg` and `snap`; other distros show `0 (dpkg), 0 (snap)`.
  - Resolution and WM rely on X11 tools, so they are often missing on Wayland.
  - Missing tools print `command not found` errors to stderr.
  - The logo is always the same Ubuntu-style logo, whatever the distro.
- **Package count is too high.**
  - `dpkg -l` output includes 5 header lines.
  - It also counts removed packages whose config files remain (`rc` state).
- **Shell always shows the bash version,** even if your login shell is zsh or fish.
- **Memory "used" includes the disk cache.** It's calculated as total − free, so it reads higher than `free -m`'s "used" column.
- **GPU misses discrete GPUs on hybrid laptops.** Only `VGA` devices are matched, and NVIDIA cards often show up as `3D controller`.
- **Uptime is shown in hours and minutes only** (no days).
- **Long values are cut off.** Each output line is capped at 256 bytes (`gcc -Wall` reports a `-Wformat-truncation` warning).

## License

Public domain ([The Unlicense](LICENSE)).
