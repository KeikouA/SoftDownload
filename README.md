# SoftDownload（轻流）1.0.0

[![开源许可 MIT](https://img.shields.io/badge/License-MIT-007e70.svg)](LICENSE)

轻流是 Windows 和 macOS 上的原生下载测速工具。它按设定速率接收 HTTP 或 HTTPS 数据，在内存中统计后丢弃。

## 下载 1.0.0

| 平台 | 下载 | 使用方法 |
| --- | --- | --- |
| Windows x64 | [单文件 EXE](https://github.com/KeikouA/SoftDownload/releases/download/v1.0.0/SoftDownload-Windows-x64-v1.0.0.exe) | 下载后直接运行。 |
| Windows x64 | [便携 ZIP](https://github.com/KeikouA/SoftDownload/releases/download/v1.0.0/SoftDownload-Windows-x64-v1.0.0.zip) | 解压后运行 `SoftDownload.exe`，包内附中文说明、截图和许可文件。 |
| macOS arm64 · Apple Silicon | [应用 ZIP](https://github.com/KeikouA/SoftDownload/releases/download/v1.0.0/SoftDownload-macOS-arm64-v1.0.0.zip) | 解压后将 `SoftDownload.app` 拖入「应用程序」文件夹。 |

Windows 版支持 Windows 10 1703 及以上版本和 Windows 11 的 x64 系统。Mac 版要求 macOS 13 或更高版本，仅适用于 Apple Silicon，不含 Intel 版本。

**Mac 首次打开**　此应用使用本机临时签名，未经 Apple 公证。macOS 可能会阻止首次打开。

查看 [1.0.0 发布说明](https://github.com/KeikouA/SoftDownload/releases/tag/v1.0.0) 或 [Mac 构建与自测指南](docs/macOS.md)。

## 快速开始

> **「测速节点」仅用于短时网络测速。** 请勿使用经典节点、在线节点或收藏的测速节点持续下载。
>
> **需要持续下载、循环下载或在后台跑下载流量时，请使用「自定义直链」。** 请添加自有或已获准重复下载的文件地址。轻流只统计接收流量，不保存下载文件。

![Windows 下载控制台与经典节点](docs/screenshots/console.png)

| 用途 | 操作 |
| --- | --- |
| 短时网络测速 | 在「测速节点」页点击「检测节点」，选择可用节点，设置较短的运行时长后点击「开始下载」。 |
| 持续或循环下载 | 切换到「自定义直链」页，点击「添加直链」，每行粘贴一个文件地址。确认导入后选择下载模式，设置限速、时长和流量上限，再点击「开始下载」。 |

运行中修改参数后，点击「应用修改」可保留累计时间和流量。关闭主窗口会停止任务并退出。需要在后台运行时，请按平台选择收起方式。

- **Windows**　最小化或点击「收起到托盘」。左键单击托盘图标恢复窗口，右键可查看记录、调速、开始、停止或退出。
- **macOS**　点击「收起到菜单栏」。点击菜单栏的向下箭头可查看速度、调速、停止或恢复窗口。

下方截图以 Windows 版为例。

## 测速节点

「检测节点」用小样本检查节点是否可用，显示的毫秒数是连接和读取样本的耗时。要测量实际下载速度，请选中节点并短时运行，查看「下载概览」中的实时速度。

| 数据源 | 分类与用途 |
| --- | --- |
| 本地节点 | 「经典节点」内置上海电信、南京江苏电信、昆山杜克大学三条 HTTP 测速直链，单份响应为 100 MiB。「我的收藏」保存常用节点。 |
| [spiritLHLS/speedtest.cn-CN-ID](https://github.com/spiritLHLS/speedtest.cn-CN-ID) | 从 CSV 读取中国大陆、中国电信、中国联通、中国移动、中国香港、中国台湾、日本、新加坡的测速节点。 |
| [Gaimoydev/better-speedtest](https://github.com/Gaimoydev/better-speedtest) | 读取[默认配置](https://github.com/Gaimoydev/better-speedtest/blob/main/assets/config.default.json)的 cdn_sources，分为国内 CDN 和全球 CDN。 |

- **收藏**。Windows 上点击「＋ 收藏」或「已收藏」，Mac 上点击节点旁的星标，即可收藏或取消收藏。最多 128 条，按实际 URL 去重，重启后保留。测速结果不会随收藏保存。
- **检测**。最多同时检测 6 个节点，每次请求取 8 KiB 样本。耗时包含连接和接收样本的时间。检测完成后只显示可用节点，按耗时升序排列并选中最快的一项。重新检测覆盖完整列表，取消会保留原结果。本地分类可点「全部节点」恢复完整列表。
- **HTTP 兼容**。在测速网分类或「我的收藏」中按需开启，默认关闭。如果测速网节点在收到响应头前出现证书或连接错误，会另行检测同一主机、相同显式端口和路径的 HTTP 地址。Windows 标为「HTTP 兼容」，Mac 显示 HTTP，点击开始后才通过此地址下载。HTTP 为明文传输。HTTPS 仍验证证书。CDN、自定义直链、节点列表更新、HTTP 拒绝和下载过程均不触发兼容检测。关闭开关可恢复原始列表，主动收藏的 HTTP 地址仍会保留。
- **在线更新**。首次选择在线分类时获取数据，点击「更新列表」可手动刷新。Mac 版后续需手动刷新。Windows 版每 24 小时刷新当前分类，检测和下载期间推迟，失败后保留上一次成功结果并在 15 分钟后重试。每分类最多 128 条。
- **故障切换**。默认关闭。断线或响应提前结束时，依次等待 2、5、10 秒重试。启用后，连续三次重试仍失败会按当前列表轮换，每个节点最多使用一次，保留累计数据。自定义直链使用各分组独立的下载模式。HTTP 429、响应异常或物理网卡检查失败会停止。

## 自定义直链与分组

![自定义直链页中的 example 分组，文件名和域名均为示例](docs/screenshots/groups.png)

1. 在「自定义直链」页选择「新建分组」，输入分组名称，例如 `example`。点击当前组名可切换分组。Windows 版可在分组菜单底部改名或删除，Mac 版可在组名旁的「…」菜单中新建、改名或删除。删除前会要求确认。
2. 点击「添加直链」，每行粘贴一个 HTTP 或 HTTPS 文件地址。Windows 上按 Ctrl + Enter 或点击「添加到分组」，Mac 上点击「确定」。同一组内重复的地址会跳过。遇到无效地址时会指出行号，本次导入整体保留在编辑区。每组最多 128 条，最多 32 组，总计最多 512 条。
3. 单击文件行选择起始项。星标用于收藏，行尾的 × 用于移除。鼠标滚轮或翻页链接可查看其他页。「只看收藏」同时限定本组检测和下载的范围。
4. 点击「检测直链」检查当前列表。检查保留导入顺序，会标出失效项。重新检测可恢复可用状态。一次最多并发检测 6 条，每条取 8 KiB 样本。
5. 在列表下方选择下载模式。所有模式都只使用一条下载连接。轮换时继续使用同一限速、计时和累计流量，后台运行时同样生效。

| 模式 | 切换方式 |
| --- | --- |
| 固定下载 | 默认模式，重复读取选中地址。可以手动重试已标记失效的单条直链。 |
| 顺序循环 | 从选中项开始，每读完一个文件按本组顺序切换，最后一项读完后回到第一项。 |
| 随机轮换 | 文件读完后，从当前组其他可用地址中随机选择下一条。 |
| 定时轮换 | 输入 1 至 86400 的整数秒，默认 60 秒。到时关闭当前请求，按顺序切换。文件提前读完时，在本次间隔内重复读取。 |

轮换仅限当前分组，跳过标记为失效的链接。只剩一条可用链接时重复使用，全部失效时停止。HTTP 404、410、网页响应和小于 1 MB 的文件会标记为失效。临时断线时先重试，三次重试仍失败会标记失效。HTTP 429 或带 Retry-After 的 503 会停止整个任务。

默认分组的「记住本组」初始关闭，新建分组初始开启。开启时保存本组已添加的完整 URL。关闭后，仅保留收藏项的本地副本，其他地址在本次运行中仍可用。未确认添加的草稿、检测结果和下载内容都不会保存。

## 运行参数

| 设置 | 默认值 | 说明 |
| --- | --- | --- |
| 下载限速 | 5 Mbps | 支持 0.1 至 10000 Mbps。8 Mbps 约为 1 MB/s。 |
| 运行时长 | 30 分钟 | 填 0 不限时，或填 0.1 至 10080 分钟。包含重试等待时间。 |
| 流量上限 | 1 GB | 填 0 不限量，或填 0.000001 至 100000 GB。1 GB 为十亿字节。 |
| 仅物理网卡（仅 Windows） | 关闭 | 默认跟随 Windows 代理和路由。开启后跳过代理，验证路由和连接的物理网卡。 |

同时设置两项限制时，先达到的限制生效。「仅手动停止」同时将时长和流量上限设为 0，取消勾选会恢复之前的值。此模式仍会因服务器拒绝或网络错误而停止。图表显示最近 60 秒的速度，Windows 版的虚线代表限速。

## 网络与本地数据

两端均在内存中统计下载量，不保存下载正文。操作系统仍可能使用分页文件或写入系统日志。

### macOS

默认跟随系统代理和路由。应用使用临时 URLSession，禁用 URL 缓存。分组和收藏加密存放于 `~/Library/Application Support/SoftDownload/library.bin`，密钥由 macOS 钥匙串保管。

### Windows

下载复用最多 64 KiB 的读取缓冲区。节点缓存和最近 80 条运行记录只在内存中保留。测速节点收藏存放于 `%LOCALAPPDATA%\SoftDownload\favorites.tsv`。自定义分组、收藏与记住的直链使用当前 Windows 账户的 DPAPI 加密，保存在 `%LOCALAPPDATA%\SoftDownload\links.dat`。完整 URL 可能含有临时访问参数，列表和运行记录不显示查询参数。

物理网卡模式会在建立连接前检查路由，收到响应头后核验本地地址和物理网卡，并在读取时复查路由。它不会强制绑定套接字。自定义回环地址可用于本机测试。需要加密时请使用可信的 HTTPS 地址。

## 仓库结构

| 目录 | 内容 |
| --- | --- |
| `src/core/` | 下载、限速、节点解析和本地存储 |
| `src/macos/` | SwiftUI 窗口与菜单栏、URLSession 网络层、加密存储和 Objective-C++ 接口 |
| `src/ui/` | Win32 窗口、界面绘制和直链分组管理 |
| `src/resources/` | 应用图标、清单和版本资源 |
| `src/vendor/` | 第三方源码 picojson |
| `docs/` | 界面截图和第三方许可声明 |
| `tests/` | C++ 回归测试和 Python 本地回环服务 |

Windows 入口是 `src/main.cpp` 和 `build.cmd`。macOS 入口是 `src/macos/SoftDownload.swift` 和 `Makefile`。`build/` 和 `release/` 仅供本地使用，不提交到 Git。

## 从源码构建

### macOS

请使用[包含 macOS 客户端的源码](https://github.com/KeikouA/SoftDownload/tree/5d276888f523149cf3bfad942d3d777e3b498bb5)或当前主分支。原 `v1.0.0` 标签早于 Mac 版合并。在安装了 Xcode 命令行工具和 Python 3 的 Mac 上，在仓库根目录运行 `make test-macos && make run`。详情见 [Mac 构建与自测指南](docs/macOS.md)。

### Windows

在 Windows 上使用 x64 UCRT 版 LLVM-MinGW。将 `LLVM_MINGW` 设为解压目录，或把工具链的 bin 目录加入 PATH。也可以将工具链按原目录名解压到 `build/toolchains/` 下，构建脚本会自动识别。在仓库根目录打开 PowerShell。

    .\build.cmd
    .\build.cmd test
    python.exe -B tests\run.py

第一条生成 `release\SoftDownload.exe`。第二条编译测试程序，第三条使用 Python 3 运行离屏窗口和本地回环测试。中间文件位于 `build/obj/`，测试程序和截图位于 `build/tests/`。

## 开源许可

轻流的原创代码采用 [MIT 许可证](LICENSE)，版权所有 © 2026 KeikouA。你可以使用、修改、分发和商用。复制或分发本软件或其实质性部分时，请保留版权声明和许可声明。

随项目提供的 picojson 使用 BSD 2-Clause 许可证，详见[第三方许可声明](docs/third-party.txt)。分发便携包时请保留 `LICENSE` 和 `docs/third-party.txt`。
