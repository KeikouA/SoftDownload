import SwiftUI
import AppKit

final class AppDelegate: NSObject, NSApplicationDelegate {
    func applicationDidFinishLaunching(_ notification: Notification) {
        NSApp.setActivationPolicy(.regular)
        NSApp.activate(ignoringOtherApps: true)
    }
    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool { true }
}

@main
@MainActor
struct SoftDownload: App {
    @NSApplicationDelegateAdaptor(AppDelegate.self) private var delegate
    @StateObject private var model = Controller()
    var body: some Scene {
        Window("SoftDownload（轻流）", id: "console") {
            Console(model: model)
                .onReceive(NotificationCenter.default.publisher(for: NSApplication.willTerminateNotification)) { _ in
                    model.stop()
                }
        }
        .defaultSize(width: 740, height: 770)
        MenuBarExtra("SoftDownload", systemImage: "arrow.down.circle") {
            MenuControls(model: model)
        }
    }
}

@MainActor
private struct MenuControls: View {
    @ObservedObject var model: Controller
    @Environment(\.openWindow) private var openWindow
    var body: some View {
        Text(model.downloading ? String(format: "%.2f Mbps · %@", model.speed, model.remaining) : model.note)
        Button("显示 SoftDownload") {
            NSApp.unhide(nil)
            openWindow(id: "console")
            for window in NSApp.windows where window.isMiniaturized { window.deminiaturize(nil) }
            NSApp.activate(ignoringOtherApps: true)
        }
        Divider()
        Menu("下载限速") {
            ForEach([2, 5, 10, 20, 50, 100], id: \.self) { value in
                Button("\(value) Mbps") { model.rate = String(value); model.apply() }
            }
        }
        Button(model.busy ? "停止任务" : "开始下载") {
            if model.busy { model.stop() } else { model.start() }
        }
        .disabled(!model.busy && model.selection == nil)
        Divider()
        Button("退出 SoftDownload") { model.stop(); NSApp.terminate(nil) }
    }
}

@MainActor
private struct Overview: View {
    @ObservedObject var model: Controller
    private func metric(_ label: String, _ text: String) -> some View {
        VStack(alignment: .leading, spacing: 5) {
            Text(label).font(.callout).foregroundStyle(.white.opacity(0.75))
            Text(text).font(.system(size: 23, weight: .medium, design: .rounded)).monospacedDigit()
                .lineLimit(1).minimumScaleFactor(0.66)
        }
        .frame(maxWidth: .infinity, alignment: .leading)
    }
    var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            HStack {
                Label("下载概览", systemImage: "arrow.down.to.line").font(.headline)
                Spacer()
                Circle().fill(model.busy ? Color.mint : Color.white.opacity(0.5)).frame(width: 7, height: 7)
                Text(model.downloading ? "运行中" : model.busy ? "处理中" : "待机").font(.caption)
            }
            HStack {
                metric("实时速度", String(format: "%.2f Mbps", model.speed))
                metric("已接收", ByteCountFormatter.string(fromByteCount: model.bytes, countStyle: .decimal))
                metric("剩余时间", model.downloading ? model.remaining : "—")
            }
            Canvas { [data = model.history] ctx, size in
                for level in [0.0, 0.5, 1.0] {
                    let y = size.height * level
                    var line = Path()
                    line.move(to: .init(x: 0, y: y)); line.addLine(to: .init(x: size.width, y: y))
                    ctx.stroke(line, with: .color(.white.opacity(0.13)))
                }
                let peak = max(1, data.max() ?? 1)
                var curve = Path()
                for (i, value) in data.enumerated() {
                    let x = size.width * CGFloat(120 - data.count + i) / 119
                    let p = CGPoint(x: x, y: size.height * (1 - value / peak))
                    if i == 0 { curve.move(to: p) } else { curve.addLine(to: p) }
                }
                ctx.stroke(curve, with: .color(.mint), lineWidth: 2)
            }.frame(height: 40)
        }
        .padding(18).foregroundStyle(.white)
        .background(LinearGradient(colors: [Color(red: 0.06, green: 0.14, blue: 0.25),
                                             Color(red: 0.03, green: 0.29, blue: 0.32)],
                                   startPoint: .topLeading, endPoint: .bottomTrailing),
                    in: RoundedRectangle(cornerRadius: 16))
    }
}

private enum Editor: String, Identifiable {
    case create = "新建分组", rename = "重命名分组", add = "添加直链", log = "运行记录"
    var id: String { rawValue }
}

@MainActor
private struct Console: View {
    @ObservedObject var model: Controller
    @State private var editor: Editor?
    @State private var confirmDelete = false
    @State private var draft = ""
    @State private var editError = ""

    private var nodeTools: some View {
        HStack {
            Picker("来源", selection: Binding(get: { model.category }, set: { model.changeCategory($0) })) {
                ForEach(model.categories.indices, id: \.self) { i in Text(model.categories[i]).tag(i) }
            }.labelsHidden()
            if model.category < 10 { Button("更新列表") { model.fetch() } }
            if model.filtered { Button("全部节点") { model.resetChecks() } }
            Spacer()
            Button("检测节点") { model.probe() }.disabled(model.allNodes.isEmpty)
        }
    }
    private var linkTools: some View {
        HStack {
            Picker("分组", selection: Binding(get: { model.groupIndex }, set: { model.selectGroup($0) })) {
                ForEach(model.library.groups.indices, id: \.self) { i in Text(model.library.groups[i].name).tag(i) }
            }.frame(maxWidth: 220)
            Menu {
                Button("新建分组") { show(.create) }
                Button("重命名分组") { show(.rename) }
                Button("删除分组", role: .destructive) { confirmDelete = true }.disabled(model.library.groups.count == 1)
            } label: { Image(systemName: "ellipsis.circle") }
            .menuStyle(.borderlessButton).fixedSize()
            Spacer()
            Button("添加直链") { show(.add) }
            Button("检测直链") { model.probe() }.disabled(model.visible.isEmpty)
        }
    }
    private var entries: some View {
        ScrollViewReader { reader in
            ScrollView {
                LazyVStack(spacing: 3) {
                    if model.visible.isEmpty {
                        Text(model.custom ? "点击「添加直链」，每行输入一个文件地址。" : "暂无节点，请切换分类或重新检测。")
                            .foregroundStyle(.secondary).padding(.vertical, 22)
                    }
                    ForEach(model.visible) { entry in
                        row(entry).id(entry.id)
                    }
                }
                .padding(4)
            }
            .onChange(of: model.selected) { value in reader.scrollTo(value) }
            .frame(minHeight: 108, maxHeight: .infinity)
            .background(Color(nsColor: .textBackgroundColor), in: RoundedRectangle(cornerRadius: 8))
        }
    }
    private func row(_ entry: Entry) -> some View {
        let star = model.custom ? entry.favorite : model.library.favorites.contains { $0.id == entry.id }
        return HStack(spacing: 10) {
            Button { model.toggleStar(entry) } label: {
                Image(systemName: star ? "star.fill" : "star").foregroundStyle(star ? Color.orange : Color.secondary)
            }.help(star ? "取消收藏" : "收藏")
            HStack {
                Text(entry.label).lineLimit(1).truncationMode(.middle)
                Spacer()
                if entry.latency < 0 { Text("失效").foregroundStyle(.red) }
                if entry.latency > 0 { Text("\(entry.latency) ms").foregroundStyle(.secondary) }
                Text(entry.address.lowercased().hasPrefix("https:") ? "HTTPS" : "HTTP")
                    .font(.caption.monospaced()).foregroundStyle(.secondary)
            }.contentShape(Rectangle()).onTapGesture { model.selected = entry.id }
            if model.custom {
                Button {
                    model.editGroup({ $0.entries.removeAll { $0.id == entry.id } },
                                    persist: model.group.remember || entry.favorite)
                } label: { Image(systemName: "xmark") }.help("移除直链")
            }
        }
        .buttonStyle(.plain).padding(8)
        .background(model.selected == entry.id ? Color.accentColor.opacity(0.18) : .clear,
                    in: RoundedRectangle(cornerRadius: 6))
    }
    @ViewBuilder private var options: some View {
        if model.custom {
            HStack(spacing: 12) {
                Picker("模式", selection: Binding(get: { model.group.mode }, set: { value in
                    model.editGroup { $0.mode = value }
                })) {
                    ForEach(model.modes.indices, id: \.self) { i in Text(model.modes[i]).tag(i) }
                }.fixedSize()
                if model.group.mode == 3 {
                    TextField("60", text: Binding(get: { model.group.interval }, set: { value in
                        model.editGroup({ $0.interval = value }, persist: false)
                    })).frame(width: 52)
                    Text("秒")
                }
                Spacer()
                Toggle("只看收藏", isOn: Binding(get: { model.onlyFavorites }, set: { value in
                    model.onlyFavorites = value; model.selectFirst()
                }))
                Toggle("记住本组", isOn: Binding(get: { model.group.remember }, set: { value in
                    model.editGroup { $0.remember = value }
                }))
            }
        } else {
            HStack {
                Toggle("故障切换", isOn: $model.fallback)
                Toggle("HTTP 兼容", isOn: $model.compatibility)
                    .onChange(of: model.compatibility) { _ in model.changeCompatibility() }
                    .help("仅测速网节点 HTTPS 连接失败时尝试明文 HTTP 样本")
                Spacer()
                Text("节点仅供短时测速").font(.callout).foregroundStyle(.secondary)
            }
        }
    }
    private func field(_ label: String, _ value: Binding<String>, _ unit: String) -> some View {
        VStack(alignment: .leading, spacing: 6) {
            Text(label).font(.callout)
            HStack {
                TextField(label, text: value).textFieldStyle(.roundedBorder)
                Text(unit).foregroundStyle(.secondary)
            }
        }
    }
    var body: some View {
        VStack(spacing: 16) {
            Overview(model: model)
            VStack(spacing: 12) {
                Picker("用途", selection: $model.custom) {
                    Text("测速节点").tag(false)
                    Text("自定义直链").tag(true)
                }
                .labelsHidden().pickerStyle(.segmented)
                .onChange(of: model.custom) { _ in model.selectFirst() }
                if model.custom { linkTools } else { nodeTools }
                entries
                options
            }
            .disabled(model.busy)
            Divider()
            HStack(spacing: 18) {
                field("下载限速", $model.rate, "Mbps")
                field("运行时长", $model.minutes, "分钟")
                field("流量上限", $model.cap, "GB")
            }
            HStack {
                Toggle("仅手动停止", isOn: Binding(get: { model.manual }, set: { model.setManual($0) }))
                Text("时长或流量填 0 表示不限").font(.caption).foregroundStyle(.secondary)
                Spacer()
                if model.downloading { Button("应用修改") { model.apply() } }
            }
            HStack {
                Text(model.note).lineLimit(1).truncationMode(.middle).foregroundStyle(.secondary)
                Spacer()
                Button("记录") { show(.log) }
                Button("收起到菜单栏") { NSApp.hide(nil) }
                Button(model.busy ? (model.downloading ? "停止下载" : "取消") : "开始下载") {
                    if model.busy { model.stop() } else { model.start() }
                }
                .keyboardShortcut(.defaultAction).buttonStyle(.borderedProminent)
                .disabled(!model.busy && model.selection == nil)
            }
        }
        .padding(20).frame(minWidth: 640, minHeight: 680)
        .tint(Color(red: 0.0, green: 0.50, blue: 0.47))
        .sheet(item: $editor) { editing($0) }
        .alert("删除分组及其全部直链？", isPresented: $confirmDelete) {
            Button("删除", role: .destructive) { model.deleteGroup() }
            Button("取消", role: .cancel) {}
        }
        .alert("SoftDownload", isPresented: Binding(get: { !model.error.isEmpty && editor == nil },
                                                    set: { if !$0 { model.error = "" } })) {
            Button("好") { model.error = "" }
        } message: { Text(model.error) }
    }

    private func show(_ action: Editor) {
        draft = action == .rename ? model.group.name : ""
        editError = ""
        editor = action
    }
    private func editing(_ action: Editor) -> some View {
        VStack(alignment: .leading, spacing: 14) {
            Text(action.rawValue).font(.title3.bold())
            if action == .add {
                Text("每行一个 HTTP 或 HTTPS 文件地址，请使用获准重复下载的直链。")
                TextEditor(text: $draft).font(.body.monospaced()).frame(height: 186)
            } else if action == .log {
                ScrollView {
                    Text(model.log.isEmpty ? "暂无已完成的任务记录。" : model.log.joined(separator: "\n"))
                        .textSelection(.enabled).frame(maxWidth: .infinity, alignment: .leading)
                }.frame(height: 180)
            } else { TextField("分组名称", text: $draft) }
            if !editError.isEmpty { Text(editError).foregroundStyle(.red) }
            HStack {
                Spacer()
                Button(action == .log ? "关闭" : "取消") { draft = ""; editor = nil }.keyboardShortcut(.cancelAction)
                if action != .log {
                    Button("确定") {
                        let ok = action == .add ? model.add(draft) : model.nameGroup(draft, create: action == .create)
                        if ok { draft = ""; editor = nil }
                        else { editError = model.error; model.error = "" }
                    }.keyboardShortcut(.defaultAction)
                }
            }
        }.padding(22).frame(width: 490)
    }
}
