# SoftDownload · 轻流 1.0.0

[简体中文](README.md) · **English**

SoftDownload is a native Windows x64 utility for testing HTTP and HTTPS download throughput. It counts incoming data in memory and discards the payload. The Chinese user interface uses C++20, Win32 and Direct2D. WinHTTP handles the connections.

![Download console with classic servers](docs/console.png)

## Quick start

1. Extract the ZIP and run **DownloadOnly.exe** on x64 Windows 10 version 1703 or later, or Windows 11. The app opens on the built-in classic list.
2. Select **检测节点** to check servers, or switch to **自定义直链** for a direct file URL that you have permission to request repeatedly. Each tab keeps its own selection or text.
3. Set a download rate and optional time and traffic limits. Click **开始下载** to start. **应用修改** applies settings without resetting elapsed time or byte counters. Quick rate buttons take effect immediately.
4. Minimize the window or click **收起到托盘** to keep downloading in the system tray. Left-click the tray icon to restore, or right-click for history, rate presets, start, stop and exit. Closing the window cancels the transfer and exits.

## Sources

| Source | Available groups |
| --- | --- |
| 本地节点 (Local) | 经典节点 (Classic) includes three built-in 100 MiB HTTP endpoints operated by Shanghai Telecom, Jiangsu Telecom in Nanjing and Duke Kunshan University. 我的收藏 (Favorites) stores selected servers locally. |
| [spiritLHLS/speedtest.cn-CN-ID](https://github.com/spiritLHLS/speedtest.cn-CN-ID) | CSV server lists for mainland China, China Telecom, China Unicom, China Mobile, Hong Kong, Taiwan, Japan and Singapore. |
| [Gaimoydev/better-speedtest](https://github.com/Gaimoydev/better-speedtest) | Domestic and global CDN sources from the [default configuration](https://github.com/Gaimoydev/better-speedtest/blob/main/assets/config.default.json). |

- **Favorites**. Click ＋ 收藏 to save the selected endpoint. Click 已收藏 or 移除 to remove it. The app saves up to 128 unique URLs, including the actual scheme selected. Custom URLs and check timings are excluded.
- **Checking**. Up to six checks run concurrently. Each request reads at most 8 KiB. The measured time includes connection setup and sample transfer. The dropdown shows only successful servers in ascending order of elapsed time and selects the fastest. Rechecking covers the entire category. Canceling preserves previous results. Use 全部节点 to clear filtering in a local group.
- **HTTP compatibility**. HTTP 兼容 is off by default. Enable it for speedtest.cn servers or favorites. If an HTTPS speed-test connection fails before headers arrive, a separate HTTP sample may be requested from the same host, explicit port and path. The result is labeled HTTP 兼容. HTTP is unencrypted. HTTPS certificate verification remains enabled. CDN sources, custom URLs, list updates, HTTP refusals and active downloads never trigger this fallback. Disabling it restores original URLs. An explicitly saved HTTP favorite remains available.
- **Updates**. An online group loads on first selection. 更新列表 refreshes it manually. The current online group refreshes every 24 hours when idle. On failure, the previous list remains cached and a retry is scheduled in 15 minutes. Up to 128 servers are retained per group. Selections and check results stay in memory for the session. A changed list or routing mode invalidates the relevant results.
- **Failover**. Temporary failures and incomplete transfers trigger up to three retries after 2, 5 and 10 seconds. Optional 故障切换 then rotates through the current list once, keeping elapsed time and total bytes. Custom links use a single endpoint. HTTP 429, invalid responses and failed adapter checks stop the session.

## Settings

| Control | Default | Range and behavior |
| --- | --- | --- |
| 下载限速 | 5 Mbps | 0.1 to 10000 Mbps. 8 Mbps is about 1 MB/s. |
| 运行时长 | 30 minutes | 0 for unlimited, or 0.1 to 10080 minutes including retry delays. |
| 流量上限 | 1 GB | 0 for unlimited, or 0.000001 to 100000 GB. 1 GB equals one billion bytes. |
| 仅物理网卡 | Off | Follow Windows proxy and route settings by default. Enable to bypass the proxy and check the physical interface. |

The first limit reached stops the transfer. 仅手动停止 sets both limits to zero and restores their previous values when unchecked. Network errors or server refusals may still end a session. The chart covers the last 60 seconds and the dashed line indicates the rate limit.

## Networking and storage

The app reuses a read buffer of up to 64 KiB and never saves download payloads. Server caches and the last 80 events reside in memory. Only changes to favorites write a file at `%LOCALAPPDATA%\SoftDownload\favorites.tsv` containing server type, display name and URL. Windows may still use its page file or record system logs.

Physical adapter mode checks the route before connecting, verifies the local address and physical interface after headers arrive, and rechecks the route while reading. It does not pin the socket to an adapter. Custom loopback URLs are supported for local tests. Completed files are requested again. Use public servers for short checks. For sustained transfers, use a large file that you own or have permission to download repeatedly. Choose a trusted HTTPS URL when encryption is required.

## Build

Use the x64 UCRT version of LLVM-MinGW. Set `LLVM_MINGW` to its extracted directory, add its bin directory to PATH, or unpack it under build with its original directory name. Run these commands in PowerShell at the repository root.

    .\build.cmd
    .\build.cmd test
    python.exe -B tests\run.py
    .\scripts\package.ps1

The first command builds `release\DownloadOnly.exe`. The second builds the test program. The third runs the offline UI and loopback tests with Python 3. The final command rebuilds and packages the app locally. Only the EXE and portable ZIP go in `release`. Checksums are saved to `build\SHA256SUMS.txt`. The ZIP includes both guides, a screenshot and [third-party notices](third-party.txt).
