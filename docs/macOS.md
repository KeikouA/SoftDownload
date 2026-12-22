# SoftDownload for macOS · 构建与自测

使用搭载 Apple Silicon 芯片且运行 macOS 13 或更高版本的 Mac，可以[直接下载 1.0.0 应用 ZIP](https://github.com/KeikouA/SoftDownload/releases/download/v1.0.0/SoftDownload-macOS-arm64-v1.0.0.zip)。解压后将 `SoftDownload.app` 拖入「应用程序」。此版本使用本机临时签名，未经 Apple 公证，系统可能阻止首次打开。

源码构建按当前终端的架构编译，Apple Silicon 对应 arm64，Intel 对应 x86_64。已在 Apple Silicon 上通过本地回归测试和主窗口启动检查。Intel 构建未经验证。请使用[包含 Mac 客户端的源码](https://github.com/KeikouA/SoftDownload/tree/5d276888f523149cf3bfad942d3d777e3b498bb5)或当前主分支，原 `v1.0.0` 标签下的源码早于 Mac 版合并。

## 构建与启动

使用独立 Command Line Tools 且默认 SDK 为 27.0 时，若已安装 macOS 26.5 SDK，构建会自动选用它，以避开 SwiftUIMacros 插件缺失问题。其他环境默认使用系统 SDK。可用 `make -B MACOS_SDK=macosx26.5 macos` 手动指定。

建议使用 Xcode 15 或更新版本的命令行工具，并安装 Python 3 以运行回环测试。在终端里输入 `cd `，把解压后含有 `Makefile` 的文件夹拖到终端，回车，然后执行

```sh
make test-macos && make run
```

- `make test-macos` 构建应用和测试程序，临时启动仅监听 127.0.0.1 的 HTTP 服务。它检查批量导入、隐私过滤、并发检测、HTTP 拒绝、失败切换、定时轮换、限速、流量上限、调速和手动停止。测试不会写入真实分组或钥匙串。
- `make run` 构建并启动应用。只想先看界面时可以单独运行这一条，无需 Python。
- `make macos` 只构建应用，输出为 `build/macos/SoftDownload.app`。采用本机临时签名，没有做公开分发签名或公证。构建不下载第三方依赖。

若系统提示找不到开发工具，可先执行 `xcode-select --install`。如遇编译错误，请保留第一条 `error:` 及其前后几行，并记录 `sw_vers -productVersion`、`uname -m`、`xcrun swiftc --version` 的输出。分享日志前请移除个人路径和直链参数。

## 界面验收

1. 进入「测速节点」，选择经典节点或在线分类，点击「检测节点」。检查仅显示可用节点，按延迟从低到高排列。切换「全部节点」恢复原列表。测速节点只用于短时网络测速。
2. 切换到「自定义直链」，从分组右侧菜单新建 `example`。添加两条获准重复下载、大小超过 1 MB 的文件直链，检查去重、收藏、仅看收藏和检测结果。含查询参数的地址应只显示主机及路径。
3. 选「定时轮换」，间隔设为 5 秒，限速 5 Mbps，运行时长 0.5 分钟，流量上限填 0。运行后修改限速并点「应用修改」，观察速度曲线、累计流量和选中行。计时结束后任务应停止。
4. 勾选「仅手动停止」，开始后点击「收起到菜单栏」。从菜单栏的向下箭头查看速度、调速、停止并恢复窗口。点击窗口关闭按钮应停止任务并退出。
5. 关闭「记住本组」，只收藏其中一条，退出并重启。该组应只保留收藏项。启用「记住本组」后再添加，重启应恢复整组。

## 网络与数据

- 跟随系统代理和路由。当前没有 Windows 的「仅物理网卡」选项。首次选择在线分类会请求列表，后续通过「更新列表」手动刷新。
- 通过临时 URLSession 和数据回调接收正文，禁用 URL 缓存、Cookie 和凭据存储。应用不会把下载正文保存为文件。系统缓冲和分页行为由 macOS 管理，应用统计值与网卡实际接收量可能存在差异。
- 支持 HTTP 经典节点及用户指定的 HTTP 地址。HTTP 为明文，推荐使用 HTTPS。自定义直链最多允许 5 次重定向，拒绝 HTTPS 降级跳转。节点列表和测速节点拒绝重定向。
- 分组及收藏使用 CryptoKit 的 AES-GCM 加密后保存在 `~/Library/Application Support/SoftDownload/library.bin`。密钥存放于钥匙串。保存的链接包含完整查询参数。若系统无法解锁原数据，程序会保留原文件。重新编译后，系统可能重新请求钥匙串访问权限。
- 本机测试不包含公网上游可用性、真实网络下的 CPU 和内存占用、菜单栏行为或跨次启动的钥匙串访问。这些项目需要手工验证。
