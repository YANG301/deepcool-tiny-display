# deepcool-tiny-display

An ultra-lightweight, driver-like C99 CPU temperature display daemon for **DeepCool DIGITAL** coolers (**Windows + Linux**). Install once and forget it — ~30 KiB native Windows binary (zero CRT, no tray icon, no Electron, no .NET, no WinRing0), zero external libraries or out-of-tree drivers on Linux.

一款面向 **九州风神（DeepCool）DIGITAL 数显风冷** 的“类驱动”极致轻量后台温度程序（**Windows + Linux**）。默认每 2 秒静默更新屏幕，Windows 成品仅约 30 KiB（零 CRT、无托盘、无网络、不依赖 WinRing0），Linux 免内核驱动且零三方库，USB 断线与休眠唤醒后自动恢复。

## Quick Install (Prebuilt Releases) · 下载即用（免编译）

Download the latest archive from **[GitHub Releases](https://github.com/YANG301/deepcool-tiny-display/releases/latest)** — no compiler required:

- **Windows x64** (`deepcool-tiny-display-*-windows-x64.zip`):
  1. Install the official signed [PawnIO](https://pawnio.eu/) driver once (AMD Zen 1–5 works out of the box; Intel Family 6 also needs signed [IntelMSR.bin](https://github.com/namazso/PawnIO.Modules/releases) placed beside `deepcool-tiny-display.exe`).
  2. Extract to a fixed folder (e.g. `C:\Program Files\DeepCoolTiny`), open PowerShell as **Administrator** in that folder, and run:
     ```powershell
     .\install-autostart.ps1
     ```
     It registers silent logon autostart and starts displaying CPU temperature immediately. Remove anytime with `.\uninstall-autostart.ps1`.
- **Linux x86_64** (`deepcool-tiny-display-*-linux-x86_64.tar.gz`):
  ```sh
  tar -xzf deepcool-tiny-display-*-linux-x86_64.tar.gz
  cd deepcool-tiny-display-*-linux-x86_64
  sudo sh install.sh --udev
  sh install.sh
  ```
  Installs the `70-` udev rule and `systemd --user` service, starting the display immediately. Remove anytime with `sh uninstall.sh && sudo sh uninstall.sh --udev`.

## Supported Hardware · 支持硬件

Verified DeepCool `VID 0x3633` 64-byte HID digital coolers:

| USB VID | PID (hex) | Model · 型号 | Protocol · 协议 |
| --- | --- | --- | --- |
| `3633` | `0001` | AK400 DIGITAL | AK 3-digit (°C / °F) |
| `3633` | `0002` | AK620 DIGITAL | AK 3-digit (°C / °F) |
| `3633` | `0003` | AK500 DIGITAL | AK 3-digit (°C / °F) |
| `3633` | `0004` | AK500S DIGITAL *(real hardware verified · 实机验证)* | AK 3-digit (°C / °F) |
| `3633` | `0008` | AG400 / AG620 DIGITAL | AG 2-digit (°C only, auto-selected · 自动切换) |

- Check attached USB IDs with `--list-devices`.
- Incompatible DeepCool families (`0005` CH560, `0009` MYSTIQUE liquid coolers, `0010`–`0012` DIGITAL PRO, SE variants without report ID `0x10`) are **intentionally excluded** from the whitelist to prevent sending mismatched HID packets.
- Do not run another USB display control suite at the same time.

- 请先通过 `--list-devices` 核对实际接入的 USB PID。
- 为避免向不同协议设备误发报文，CH560（`0005`）、MYSTIQUE 水冷（`0009`）、DIGITAL PRO（`0010`–`0012`）及 SE 系列默认不在白名单内。请勿与官方控制中心等其他数显软件同时运行。

## Architecture · 架构

```text
src/
├── core/                  # Portable C99 core (zero OS dependencies, integer m°C math)
│   ├── protocol.{h,c}     # DeepCool VID 0x3633 whitelist & AK/AG 64-byte HID encoder
│   ├── cpu_decode.{h,c}   # AMD 17h/19h/1Ah SMN, Intel MSR & Linux hwmon/thermal scorer
│   ├── config.{h,c}       # Cross-platform CLI argument parser
│   └── self_test.c        # Built-in offline protocol & decoder checks
├── win32/                 # Freestanding Win32 x64 backend (PawnIO + HID + ToolBox IPC)
└── linux/                 # Pure POSIX C99 backend (sysfs hwmon/thermal + hidraw + flock)
packaging/
├── windows/               # MinGW build script & Task Scheduler autostart scripts
└── linux/                 # udev rule (70-*), systemd user service & install/uninstall scripts
tests/
├── test_core.c            # Portable C99 unit tests
└── test_linux.sh          # Simulated sysfs/hidraw/daemon integration tests
```

## Windows x64

Build with MinGW-w64 (`gcc` + `windres`; uses GNU Make when present, or compiles directly without Make). Omit `-MingwBin` if MinGW is already on `PATH`.

在仓库根目录执行（离线构建与自检无需管理员权限）：

```powershell
.\packaging\windows\build-mingw.ps1 -MingwBin 'C:\mingw64\bin' -Test
$display = '.\build\deepcool-tiny-display.exe'
& $display --list-devices
& $display --help
```

For hardware temperature reading on Windows, install the official signed [PawnIO driver](https://pawnio.eu/) and run with Administrator privileges:
- **AMD Ryzen (Family `17h` / `19h` / `1Ah`, Zen 1–5)**: works out of the box using the embedded unmodified signed `AMDFamily17.bin` resource.
- **Intel Core (Family `6`)**: place the official signed [IntelMSR.bin](https://github.com/namazso/PawnIO.Modules/releases) next to `deepcool-tiny-display.exe` (reads one logical core's digital thermal sensor).

Windows 温度读取依赖官方签名的 [PawnIO 驱动](https://pawnio.eu/)（兼容 Windows 11 内核隔离 / HVCI，无需 WinRing0）：AMD Zen 1–5 开箱即用；Intel Family 6 需将官方签名 `IntelMSR.bin` 放在程序同级目录。

```powershell
& $display --probe
& $display --status
& $display --pid 0004
```

- `--probe` prints the reading to the console and also writes UTF-16LE `检测结果.txt` next to the executable (when writable) for ToolBox compatibility.
- `--status` prints to the console/pipe when invoked from CLI/scripts, or opens a status dialog when launched without a console.
- Preserves the ToolBox session mutex, stop event, and 24-byte shared status mapping (`--stop` also stops a running legacy worker in the same session).

Optional logon autostart (run PowerShell as Administrator; keep the binary in a fixed admin-protected folder):

可选开机无感自启（管理员 PowerShell 执行，卸载不会中断当前进程）：

```powershell
.\packaging\windows\install-autostart.ps1 -Exe 'C:\Program Files\DeepCoolTiny\deepcool-tiny-display.exe'
.\packaging\windows\uninstall-autostart.ps1
```

## Linux

Requires only a C99 compiler (`gcc` or `clang`), POSIX.1-2008 libc, and GNU Make — zero external libraries and zero out-of-tree kernel drivers.

只需 C99 编译器、POSIX 标准库和 GNU Make，免驱动且零外部依赖：

```sh
make
make test
./build/deepcool-tiny-display --probe
./build/deepcool-tiny-display --list-devices
./build/deepcool-tiny-display --once
./build/deepcool-tiny-display --interval 2000 --alarm 90
```

- Auto-selects the highest-priority valid CPU sensor: `k10temp`/`zenpower` (`Tdie` > `Tctl`) > `coretemp` (`Package id 0` > `Package id N` > `Core`) > `hwmon x86_pkg_temp` > `thermal_zone x86_pkg_temp` > `acpitz`, rejecting faulty readings outside `-10..150 °C`. Override any time with `--hwmon <path>`.
- Uses an `fcntl` single-instance lock on `$XDG_RUNTIME_DIR/deepcool-tiny-display.pid` (fallback `/tmp/deepcool-tiny-display-<uid>`) so stale PID files can never signal unrelated processes.

Install udev rule (as root, installed under `70-` before systemd's `73-seat-late.rules` ACL pass) and user systemd service (as your desktop user):

安装 udev 权限规则与 systemd 用户服务：

```sh
sudo sh packaging/linux/install.sh --udev
# Reconnect USB · 重新插拔 USB
sh packaging/linux/install.sh
~/.local/bin/deepcool-tiny-display --status
```

Uninstall · 卸载：

```sh
sh packaging/linux/uninstall.sh
sudo sh packaging/linux/uninstall.sh --udev
```

## CLI Options · 命令行参数

| Option | Description · 说明 |
| --- | --- |
| `--interval <ms>` | Refresh interval `500`–`60000` ms (default `2000`) · 刷新间隔 |
| `--alarm <C>` | High-temperature icon threshold `0`–`199` °C (default `90`) · 告警阈值 |
| `--fahrenheit`, `-F` | Display Fahrenheit (AK 3-digit only) · 显示华氏度（仅三位屏） |
| `--pid <hex>` | Target one supported USB PID (e.g. `0004` or `0x0004`) · 指定设备 PID |
| `--ag-2digit` | Force 2-digit AG layout (auto-selected for PID `0008`, °C only) · 两位屏协议 |
| `--hwmon <path>` | Linux only: explicit millidegree Celsius sysfs path · 指定温度文件 |
| `--once` | Send one reading and exit · 单次发送并退出 |
| `--probe` | Read CPU temperature without writing to USB · 只读探测温度 |
| `--list-devices` | List supported USB IDs and attached displays · 列出支持与已连接设备 |
| `--status` | Show running worker status · 查看运行状态 |
| `--stop` | Gracefully stop the running worker · 停止后台进程 |
| `--self-test` | Run built-in offline protocol & decoder checks · 运行离线自检 |
| `--version`, `-V` | Print version · 打印版本号 |
| `--help`, `-h` | Print usage · 显示帮助 |

## License · 开源许可

- Project source code, tests, and packaging: **MIT License** ([LICENSE](LICENSE)).
- Embedded Windows PawnIO AMD module (`third_party/pawnio/AMDFamily17.bin`, unmodified official signed binary): **LGPL-2.1-or-later** — see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). The Linux build does not use or include PawnIO.
