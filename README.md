# SoftDownload（轻流）

轻流是一款适用于 Windows 和 macOS 的下载测速工具。你可以设置下载速度、运行时长和流量上限，实时查看速度曲线和累计流量。轻流在内存中统计接收量，不保存下载文件。

## 下载与安装

| 系统 | 下载 | 使用方法 |
| --- | --- | --- |
| Windows 10 1703 及以上、Windows 11（x64） | [单文件 EXE](https://github.com/KeikouA/SoftDownload/releases/download/v1.0.0/SoftDownload-Windows-x64-v1.0.0.exe) · [便携 ZIP](https://github.com/KeikouA/SoftDownload/releases/download/v1.0.0/SoftDownload-Windows-x64-v1.0.0.zip) | 直接运行 EXE，或解压后运行 `SoftDownload.exe`。 |
| macOS 13 及以上 | [源码 ZIP](https://github.com/KeikouA/SoftDownload/archive/refs/heads/main.zip) | 解压后进入源码目录，运行 `make run`。[编译指南](docs/macOS.md) |

## 快速开始

> **「测速节点」仅用于短时网络测速。持续或循环下载请使用「自定义直链」，并且只添加自有或获准重复下载的地址。**

1. **选择来源**　测速时点击「检测节点」并选择可用节点。使用自定义直链时，点击「添加直链」，每行粘贴一个文件地址。
2. **开始下载**　填写限速、时长和流量上限，点击「开始下载」。运行中调整参数后点击「应用修改」，计时和流量会继续累计。
3. **后台运行**　Windows 可收起到系统托盘，macOS 可收起到菜单栏。两端都能在后台调速或停止任务。关闭主窗口会停止任务并退出。

<p>
  <img src="docs/screenshots/console.png" alt="Windows 版测速节点与实时速度曲线" width="48%">
  <img src="docs/screenshots/groups.png" alt="Windows 版自定义直链与 example 分组" width="48%">
</p>

## 测速节点

| 数据源 | 可选分类 |
| --- | --- |
| 本地节点 | 经典节点（上海电信、南京江苏电信、昆山杜克大学）、我的收藏 |
| [spiritLHLS/speedtest.cn-CN-ID](https://github.com/spiritLHLS/speedtest.cn-CN-ID) | 中国大陆、电信、联通、移动、香港、台湾、日本、新加坡 |
| [Gaimoydev/better-speedtest](https://github.com/Gaimoydev/better-speedtest) | 国内 CDN、全球 CDN |

- **检测与排序**　最多同时检测 6 个节点，只显示可用节点，按耗时从低到高排列。毫秒数包含连接和读取 8 KiB 样本的时间，实际下载速度请看运行时的曲线。
- **收藏与更新**　最多收藏 128 个节点。首次选择在线分类时自动获取列表，之后可点击「更新列表」。Windows 还会每 24 小时刷新当前分类，失败后保留旧列表并在 15 分钟后重试。
- **HTTP 兼容**　默认关闭。开启后，仅在测速网节点的 HTTPS 连接或证书检查失败时尝试 HTTP 检测。HTTP 使用明文传输。
- **故障切换**　断线后依次等待 2、5、10 秒重试。开启「故障切换」后，三次重试仍失败会切换到下一节点，保留累计时间和流量。

## 自定义直链与分组

在「自定义直链」中新建分组，批量添加 HTTP 或 HTTPS 文件地址。Windows 可按 `Ctrl + Enter` 确认，Mac 可从组名旁的「…」菜单管理分组。

每组最多 128 条，最多 32 组，总计不超过 512 条。组内自动去重。「检测直链」按原顺序标出失效项，开启「只看收藏」后只检测和下载收藏项。

| 模式 | 切换方式 |
| --- | --- |
| 固定下载 | 重复读取选中的文件。 |
| 顺序循环 | 读完后切换到下一条，末尾回到第一条。 |
| 随机轮换 | 读完后随机选择组内另一条可用直链。 |
| 定时轮换 | 按顺序定时切换，间隔 1 至 86400 秒，默认 60 秒。 |

每次只使用一条下载连接。轮换时跳过失效项，沿用限速、计时和累计流量。返回网页、HTTP 404 或 410、文件小于 1 MB 的链接会标记为失效。所有直链失效或服务器要求限流时，任务停止。

**记住本组**　默认分组初始关闭，新建分组初始开启。开启时保存组内全部直链，关闭时只保存收藏项。保存的地址包含完整查询参数。

## 运行参数

| 参数 | 默认值 | 可选范围 |
| --- | --- | --- |
| 下载限速 | 5 Mbps | 0.1 至 10000 Mbps，8 Mbps 约为 1 MB/s |
| 运行时长 | 30 分钟 | 0.1 至 10080 分钟，填 `0` 不限时 |
| 流量上限 | 1 GB | 0.000001 至 100000 GB，填 `0` 不限量 |

达到时长或流量上限，任务就会停止。勾选「仅手动停止」可同时取消两项限制，网络错误或服务器拒绝请求仍可能使任务停止。

## 网络与本地数据

默认跟随系统代理和路由。下载正文和检测结果不保存到文件，操作系统仍可能使用分页文件或写入日志。

### Windows

可开启「仅物理网卡」跳过代理并检查连接所用的网卡。无法确认物理网卡直连时，任务停止。

节点收藏保存在 `%LOCALAPPDATA%\SoftDownload\favorites.tsv`。分组和直链由 Windows 当前账户通过 DPAPI 加密，保存在同目录的 `links.dat`。

### macOS

使用临时 URLSession，禁用 URL 缓存。分组和收藏加密保存在 `~/Library/Application Support/SoftDownload/library.bin`，密钥由系统钥匙串保管。

## 仓库结构

| 目录 | 内容 |
| --- | --- |
| `src/core/` | C++ 下载控制、节点解析、直链管理及 Windows 网络和存储实现 |
| `src/ui/`、`src/resources/` | Windows 界面、图标和版本资源 |
| `src/macos/` | SwiftUI 界面、菜单栏、网络、存储和 Objective-C++ 接口 |
| `src/vendor/` | 第三方库 picojson |
| `tests/`、`docs/` | 回归测试、使用文档、截图和许可声明 |

## 从源码构建

在项目根目录执行以下命令。运行回环测试需要 Python 3。

### Windows

使用 x64 UCRT 版 LLVM-MinGW。将 `LLVM_MINGW` 设为工具链目录，或将其 `bin` 目录加入 `PATH`。

```powershell
.\build.cmd                 # 生成 release\SoftDownload.exe
.\build.cmd test            # 编译测试程序
python.exe -B tests\run.py  # 运行回环测试
```

### macOS

首次编译前，请先安装 Xcode 命令行工具（`xcode-select --install`）。解压[源码 ZIP](https://github.com/KeikouA/SoftDownload/archive/refs/heads/main.zip)，在包含 `Makefile` 的目录中打开终端。

```sh
make run         # 构建并启动应用
make test-macos  # 可选，运行回环测试
```

编译完成后，可将 `build/macos/SoftDownload.app` 拖入「应用程序」。已在 Apple Silicon 上测试，Intel Mac 尚未验证。

## 开源许可

SoftDownload 采用 [MIT 许可证](LICENSE)。picojson 采用 BSD 2-Clause 许可证，详见[第三方声明](docs/third-party.txt)。分发时请保留两份许可声明。
