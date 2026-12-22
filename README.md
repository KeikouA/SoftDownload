# SoftDownload（轻流）

轻流是一款适用于 Windows 和 macOS 的下载测速工具。它实时显示下载速度和累计流量，在内存中统计数据，不保存下载文件。

## [下载 v1.0.0](https://github.com/KeikouA/SoftDownload/releases/tag/v1.0.0)

| 系统 | 下载 | 使用方法 |
| --- | --- | --- |
| Windows 10 1703 及以上、Windows 11（x64） | [单文件 EXE](https://github.com/KeikouA/SoftDownload/releases/download/v1.0.0/SoftDownload-Windows-x64-v1.0.0.exe) · [便携 ZIP](https://github.com/KeikouA/SoftDownload/releases/download/v1.0.0/SoftDownload-Windows-x64-v1.0.0.zip) | 直接运行 EXE，或解压后运行 `SoftDownload.exe`。 |
| macOS 13 及以上（Apple Silicon） | [应用 ZIP](https://github.com/KeikouA/SoftDownload/releases/download/v1.0.0/SoftDownload-macOS-arm64-v1.0.0.zip) | 解压后将 `SoftDownload.app` 拖入「应用程序」。 |

Mac 版未经 Apple 公证，系统可能会阻止首次打开。

## 使用

- **「测速节点」仅用于短时网络测速。** 点击「检测节点」，选择可用节点，设置较短的时长后点击「开始下载」。
- **持续或循环下载**　请使用「自定义直链」，只添加自有或获准重复下载的地址。支持批量导入、分组管理、固定下载、顺序循环、随机轮换和定时轮换。

运行时可随时调速。时长或流量上限填 `0` 表示不限制该项，也可勾选「仅手动停止」。

后台运行时，Windows 可收起到系统托盘，macOS 可收起到菜单栏。关闭主窗口会停止任务并退出。

<p>
  <img src="docs/screenshots/console.png" alt="测速节点与实时速度曲线" width="48%">
  <img src="docs/screenshots/groups.png" alt="自定义直链与 example 分组" width="48%">
</p>

## 从源码构建

- Windows 安装 LLVM-MinGW（x64 UCRT）并将 `bin` 目录加入 `PATH`，在项目根目录运行 `.\build.cmd`。
- macOS 安装 Xcode 命令行工具后运行 `make run`。详见 [Mac 构建与自测指南](docs/macOS.md)。

在线节点来自 [speedtest.cn-CN-ID](https://github.com/spiritLHLS/speedtest.cn-CN-ID) 和 [better-speedtest](https://github.com/Gaimoydev/better-speedtest)。

[MIT 许可证](LICENSE) · [第三方声明](docs/third-party.txt)
