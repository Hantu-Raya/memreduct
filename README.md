<h1 align="center">Mem Reduct++</h1>

<p align="center">
	<b>Mem Reduct is created and maintained by <a href="https://github.com/henrypp">Henry++</a>.</b><br />
	Mem Reduct++ is an unofficial fork of <a href="https://github.com/henrypp/memreduct">henrypp/memreduct</a> with Windows 11 24H2/25H2 fixes and pagefile tools.<br />
	It is not affiliated with or endorsed by Henry++. Report problems with this fork <a href="https://github.com/Hantu-Raya/memreduct/issues">here</a>, not upstream.
</p>

<p align="center">
	<a href="https://github.com/Hantu-Raya/memreduct/releases"><img src="https://img.shields.io/github/v/release/Hantu-Raya/memreduct?style=flat-square&include_prereleases&label=fork%20release" /></a>
	<a href="https://github.com/Hantu-Raya/memreduct/releases"><img src="https://img.shields.io/github/downloads/Hantu-Raya/memreduct/total.svg?style=flat-square&label=fork%20downloads" /></a>
	<a href="https://github.com/Hantu-Raya/memreduct/issues"><img src="https://img.shields.io/github/issues-raw/Hantu-Raya/memreduct.svg?style=flat-square&label=fork%20issues" /></a>
	<a href="https://github.com/Hantu-Raya/memreduct/blob/fork/win11-pagefile/LICENSE"><img src="https://img.shields.io/github/license/Hantu-Raya/memreduct?style=flat-square" /></a>
	<a href="https://github.com/henrypp/memreduct"><img src="https://img.shields.io/badge/upstream-henrypp%2Fmemreduct-blue?style=flat-square" /></a>
</p>

-------

<p align="center">
	<img src="/images/memreduct.png?cachefix" />
</p>

### Description:
Lightweight real-time memory management application to monitor
and clean system memory on your computer.

The program used undocumented internal system features (Native API) to clear system cache (system working set, working set, standby page lists, modified page lists) with variable result ~10-50%. Application it is compatible with <s>Windows XP SP3</s> Windows 7 SP1 and higher operating systems.

### Download (fork build):
Download `memreduct-plusplus-<version>-x64.exe` from [this fork's releases](https://github.com/Hantu-Raya/memreduct/releases) and run it, or put it in place of an installed `memreduct.exe`. Builds are x64 only; the window title says "Mem Reduct++" and *Help → About* says "unofficial Windows 11 fork". Official installer and portable builds by Henry++ are on [henrypp/memreduct releases](https://github.com/henrypp/memreduct/releases). Administrator rights are required for cleaning.

Mem Reduct++ keeps Mem Reduct's settings folder (`%APPDATA%\Henry++\Mem Reduct`) and its "Load on system startup" entry, so it can replace an installed Mem Reduct and reuse its settings. Back up your copy first. Run only one of the two at a time.

```
To activate portable mode, create "memreduct.ini" in application folder, or move it from "%APPDATA%\Henry++\Mem Reduct".
```

### Fork additions (Windows 11 24H2/25H2):
<p align="center">
	<img src="/images/fork-main-window.png" alt="Main window with the new Commit charge, Memory lists and Pagefiles groups" />
	<img src="/images/fork-pagefile-report.png" alt="File → Pagefile report" />
</p>

- Cleaning runs on a worker thread, so the window stays responsive ([upstream #312](https://github.com/henrypp/memreduct/issues/312)). Measured on 25H2 26200: 3.5.2 blocked its UI for the whole clean (299 ms here), the fork for at most 7 ms.
- "Commit charge" (Task Manager "Committed"), "Memory lists" (standby/modified/free) and "Pagefiles" (one row per pagefile, used / size) groups. Percentages no longer show NaN when no pagefile exists ([upstream #262](https://github.com/henrypp/memreduct/issues/262), [#263](https://github.com/henrypp/memreduct/issues/263)).
- **File → Pagefile report**: per-pagefile usage, peak and configured size, commit charge, modified pages bound for the pagefile, and processes ranked by private commit not in RAM (pagefile, compressed, or never touched). Each process amount is an upper bound on what it could have in the pagefile, not a measurement.
- **Settings → Do not flush modified pages when pagefile is N% full** (default on, 90%): flushing the modified list writes into the pagefile, so it is skipped when the pagefile is nearly full.
- **Settings → Protect pagefile when the PC is off**: Windows encrypts the pagefile (`NtfsEncryptPagingFile`) with a key that is gone when the PC is off, so shutting down takes no longer. Starts at the next restart; that one and the one after it also wipe the old contents. Replaces the slow "Wipe pagefile at shutdown" of 3.5.3.4; where that is on it stays on, and one click here switches it off ([why](docs/adr/0008-encrypt-the-pagefile-instead-of-wiping-it.md)).
- **Settings → Smart standby purge** (ISLC-style): purges the standby list only when standby > X MB and free < Y MB, at most every 30 s, silently.
- "Modified file cache" flushes fixed local volumes only (no removable, network or offline volumes).
- Updates come from this fork: at startup (when *Settings → Periodically check for updates* is on) and from *Help → Check for updates*, Mem Reduct++ reads this repository's [`VERSION`](VERSION) file, downloads the newer release exe and, after you confirm the Windows prompt, replaces the installed copy, keeping your settings, then starts it again as your user. *Help → Website* opens this fork, so fork problems are not sent to Henry++. From 3.5.3.2 on, an update is installed only if `VERSION` carries a valid signature from the maintainer's offline key (ECDSA P-256; the public key is built into the app) and the downloaded exe matches the SHA-256 listed in it, so a compromised GitHub account or download cannot push code to installed copies. The exe itself is not code-signed, so Windows SmartScreen may still warn on first download.
- Fixes for bugs that also exist upstream: the "Clean when above" and "Clean every" tray submenus are sorted by value (the sort compared array addresses), and intervals of 1–4 minutes show up and are ticked in the tray menu.

About "cleaning the pagefile": measured on Windows 11 25H2, only the owning process can release its pagefile space by freeing or modifying (writing to) that memory, or exiting. The report's process ranking includes private commit that was never touched, so each amount is an upper bound on what that process could have in the pagefile, not a measurement of pagefile contents or an amount restarting it would necessarily release. Reading pages back into RAM (prefetching, `ReadProcessMemory`, or reading them) does not release pagefile space, and no supported API releases it for another process. Writing into other processes' memory would risk corrupting data and trip anti-cheat/EDR, so the fork displays actual per-pagefile usage instead of rewriting foreign memory. Unused data sitting in the pagefile does not slow the system down; what does is heavy *paging activity*, which happens when commit is high and RAM is short.

`memreduct.ini` keys (section `[memreduct]`):

| Key | Default | Meaning |
|---|---|---|
| `PagefileGuardEnable` | `true` | Enable the pagefile guard |
| `PagefileGuardPercent` | `90` | Pagefile usage (%) at which the modified page list is not flushed |
| `SmartStandbyEnable` | `false` | Enable smart standby purge |
| `SmartStandbyListMB` | `1024` | Purge when the standby list is at least this large... |
| `SmartStandbyFreeMB` | `1024` | ...and free memory is below this |
| `WorkingSetExclusions` | (empty) | `game.exe; obs64.exe` - processes skipped by working set trimming |

Build without Visual Studio: `build_portable.bat [path\to\portable-msvc]` (toolchain from [portable-msvc.py](https://gist.github.com/mmozeiko/7f3162ec2988e81e56d5c4e22cde9977)), with the [routine fork](https://github.com/Hantu-Raya/routine/tree/fork/win11-pagefile) (branch `fork/win11-pagefile`) cloned as `routine` inside this folder or as `..\routine` next to it. See [docs/BUILD.md](docs/BUILD.md).

### System requirements:
- Windows 7, 8, 8.1, 10, 11 (64-bit/ARM64)
- An SSE2-capable CPU
- <s>KB2533623</s> [KB3063858](https://www.microsoft.com/en-us/download/details.aspx?id=47442) update for Windows 7 was required
- Fork builds: x64 only, tested on Windows 11 25H2 (build 26200)

### Donate to Henry++ (original author):
- [Bitcoin](https://www.blockchain.com/btc/address/1LrRTXPsvHcQWCNZotA9RcwjsGcRghG96c) (BTC)
- [Ethereum](https://www.blockchain.com/explorer/addresses/eth/0xe2C84A62eb2a4EF154b19bec0c1c106734B95960) (ETH)
- [Yandex Money](https://yoomoney.ru/to/4100115776040583) (RUB)
- [Paypal](https://paypal.me/henrypp) (USD)

### Support the fork:
- [Ko-fi](https://ko-fi.com/hanturaya) (Hantu-Raya, maintainer of Mem Reduct++)

### GPG Signature:
Official Henry++ binaries have GPG signature `memreduct.exe.sig` in application folder. **Fork builds are not signed with this key**; check them against the SHA-256 published on the [fork release page](https://github.com/Hantu-Raya/memreduct/releases) instead.

- Public key: [pubkey.asc](https://raw.githubusercontent.com/henrypp/builder/master/pubkey.asc) ([pgpkeys.eu](https://pgpkeys.eu/pks/lookup?op=index&fingerprint=on&search=0x5635B5FD))
- Key ID: 0x5635B5FD
- Fingerprint: D985 2361 1524 AB29 BE73 30AC 2881 20A7 5635 B5FD
---
- Original author: [Henry++](https://github.com/henrypp) - [henrypp/memreduct](https://github.com/henrypp/memreduct)
- Mem Reduct++ is made and maintained by [Hantu-Raya](https://github.com/Hantu-Raya) - [Hantu-Raya/memreduct](https://github.com/Hantu-Raya/memreduct) - report fork problems in [fork issues](https://github.com/Hantu-Raya/memreduct/issues)
---
(c) 2011-2026 Henry++. Fork changes are released under the same [GPL-3.0 license](LICENSE).
