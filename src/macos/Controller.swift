import AppKit
import Combine

@MainActor
final class Controller: ObservableObject {
    enum Operation { case fetch, probe, download }
    let categories = SDCategories()
    let modes = ["固定下载", "顺序循环", "随机轮换", "定时轮换"]
    @Published var custom = false
    @Published var category = 10
    @Published var groupIndex = 0
    @Published var selected = ""
    @Published var onlyFavorites = false
    @Published var fallback = false
    @Published var compatibility = false
    @Published var rate = "5"
    @Published var minutes = "30"
    @Published var cap = "1"
    @Published var note = "请选择测速节点，持续下载请使用自定义直链。"
    @Published var error = ""
    @Published var speed = 0.0
    @Published var bytes: Int64 = 0
    @Published var elapsed = 0.0
    @Published var history: [Double] = []
    @Published var log: [String] = []
    @Published var operation: Operation?
    @Published private(set) var library = Library()
    @Published private var lists = [10: SDClassic().map(Entry.init)]
    @Published private var checked: [Int: [Entry]] = [:]
    private var work: SDWork?
    private var timer: Timer?
    private var snapshot: [Entry] = []
    private var cancelled = false
    private var readOnly = false
    private var seconds = 0.0
    private var lastTime = 0.0
    private var lastBytes: Int64 = 0
    private var previousLimits = ("30", "1")

    init() {
        do { library = try Library.load() }
        catch {
            readOnly = true
            self.error = "无法解锁本地分组，已保护原文件。检查钥匙串权限后重新打开应用。"
        }
        selectFirst()
    }

    var group: LinkGroup { library.groups.indices.contains(groupIndex) ? library.groups[groupIndex] : library.groups[0] }
    var busy: Bool { operation != nil }
    var downloading: Bool { operation == .download }
    var manual: Bool { minutes == "0" && cap == "0" }
    var remaining: String {
        guard seconds > 0 else { return "不限时" }
        let n = max(0, Int(ceil(seconds - elapsed)))
        return String(format: "%02d:%02d:%02d", n/3600, n/60%60, n%60)
    }
    var allNodes: [Entry] { category == 11 ? library.favorites : lists[category] ?? [] }
    var filtered: Bool { checked[category] != nil }
    var visible: [Entry] {
        if custom { return group.entries.filter { !onlyFavorites || $0.favorite } }
        return checked[category] ?? allNodes
    }
    var selection: Entry? { visible.first { $0.id == selected } }
    func selectFirst() { selected = visible.first?.id ?? "" }
    func resetChecks() { checked[category] = nil; selectFirst() }
    func changeCompatibility() { checked.removeAll(); selectFirst() }
    func changeCategory(_ index: Int) {
        category = index
        selectFirst()
        if category < 10 && lists[category] == nil { fetch() }
    }
    func selectGroup(_ index: Int) {
        groupIndex = index
        onlyFavorites = false
        selectFirst()
    }
    func setManual(_ enabled: Bool) {
        if enabled {
            previousLimits = (minutes, cap)
            minutes = "0"; cap = "0"
        } else { (minutes, cap) = previousLimits }
    }

    @discardableResult
    private func store(_ updated: Library, persist: Bool = true) -> Bool {
        if persist {
            guard !readOnly else { error = "当前无法保存，请检查钥匙串。"; return false }
            do { try updated.save() }
            catch { self.error = "保存失败，请检查钥匙串或目录权限。原列表已保留。"; return false }
        }
        library = updated
        return true
    }
    func editGroup(_ edit: (inout LinkGroup) -> Void, persist: Bool = true) {
        var next = library
        edit(&next.groups[groupIndex])
        if store(next, persist: persist) {
            if visible.isEmpty { onlyFavorites = false }
            if selection == nil { selectFirst() }
        }
    }
    func nameGroup(_ raw: String, create: Bool) -> Bool {
        let name = raw.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !name.isEmpty, name.count <= 32, !name.contains("\n"),
              !library.groups.indices.contains(where: {
                  (create || $0 != groupIndex) && library.groups[$0].name.caseInsensitiveCompare(name) == .orderedSame
              }) else { error = "分组名称需要 1 至 32 个字符，且不能重复。"; return false }
        var next = library
        if create {
            guard next.groups.count < 32 else { error = "最多可创建 32 个分组。"; return false }
            next.groups.append(LinkGroup(name: name, remember: true))
        } else { next.groups[groupIndex].name = name }
        guard store(next) else { return false }
        if create { selectGroup(next.groups.count - 1) }
        return true
    }
    func deleteGroup() {
        guard library.groups.count > 1 else { return }
        var next = library
        next.groups.remove(at: groupIndex)
        let previous = groupIndex
        groupIndex = 0
        if store(next) { selectGroup(0) } else { groupIndex = previous }
    }
    func add(_ text: String) -> Bool {
        let result = SDImport(text)
        guard result.message.isEmpty else { error = result.message; return false }
        let known = Set(group.entries.map(\.address))
        let added = result.items.map(Entry.init).filter { !known.contains($0.address) }
        guard let first = added.first else { error = "这些直链已在当前分组。"; return false }
        guard group.entries.count + added.count <= 128,
              library.groups.reduce(0, { $0 + $1.entries.count }) + added.count <= 512 else {
            error = "每组最多 128 条，所有分组共 512 条。"; return false
        }
        var next = library
        next.groups[groupIndex].entries += added
        guard store(next, persist: group.remember) else { return false }
        onlyFavorites = false
        selected = first.id
        note = "已添加 \(added.count) 条直链。"
        return true
    }
    func toggleStar(_ entry: Entry) {
        if custom {
            guard let index = group.entries.firstIndex(where: { $0.id == entry.id }) else { return }
            editGroup { $0.entries[index].favorite.toggle() }
        } else {
            var next = library
            if next.favorites.contains(where: { $0.id == entry.id }) {
                next.favorites.removeAll { $0.id == entry.id }
            } else {
                guard next.favorites.count < 128 else { error = "最多收藏 128 个节点。"; return }
                next.favorites.append(entry)
            }
            if store(next) {
                checked[11] = nil
                if selection == nil { selectFirst() }
            }
        }
    }

    func fetch() {
        guard !busy, !custom, category < 10 else { return }
        note = "正在更新 \(categories[category])"
        begin(SDFetch(category), .fetch)
    }
    func probe() {
        guard !busy else { return }
        snapshot = custom ? visible : allNodes
        guard !snapshot.isEmpty else { note = "没有可检测的地址。"; return }
        begin(SDProbe(snapshot.map(\.item), !custom && compatibility), .probe)
    }
    func start() {
        guard !busy else { return }
        let entries = visible
        guard let index = entries.firstIndex(where: { $0.id == selected }) else {
            error = "请先选择有效的地址。"; return
        }
        error = SDValidate(rate, minutes, cap)
        guard error.isEmpty else { return }
        let mode = custom ? group.mode : 0
        let interval = Int(group.interval) ?? 0
        if mode == 3 && !(1...86400).contains(interval) { error = "轮换间隔应为 1 至 86400 秒。"; return }
        if mode == 3 && group.remember && !store(library) { return }
        snapshot = Array(entries[index...]) + Array(entries[..<index])
        if custom && mode != 0 { snapshot.removeAll { $0.latency < 0 } }
        else if custom || !fallback { snapshot = [entries[index]] }
        guard !snapshot.isEmpty else { error = "没有可轮换的地址，请重新检测。"; return }
        history = []; log = []; speed = 0; bytes = 0; elapsed = 0; lastTime = 0; lastBytes = 0
        seconds = (Double(minutes.replacingOccurrences(of: ",", with: ".")) ?? 0) * 60
        begin(SDStart(snapshot.map(\.item), mode, interval, rate, minutes, cap), .download)
    }
    func apply() {
        guard let work, downloading else { return }
        error = SDValidate(rate, minutes, cap)
        guard error.isEmpty else { return }
        seconds = (Double(minutes.replacingOccurrences(of: ",", with: ".")) ?? 0) * 60
        SDChange(work, rate, minutes, cap)
    }
    func stop() {
        cancelled = true
        work?.cancel()
        note = "正在停止…"
    }
    private func begin(_ task: SDWork, _ type: Operation) {
        cancelled = false
        operation = type
        work = task
        timer = Timer.scheduledTimer(withTimeInterval: 0.25, repeats: true) { [weak self] _ in
            Task { @MainActor in self?.tick() }
        }
        tick()
    }
    private func tick() {
        guard let task = work, let type = operation else { return }
        if type == .download {
            bytes = task.received
            elapsed = task.elapsed
            if elapsed - lastTime >= 0.49 {
                speed = Double(bytes - lastBytes) * 8e-6 / (elapsed - lastTime)
                history.append(speed)
                if history.count > 120 { history.removeFirst() }
                lastBytes = bytes; lastTime = elapsed
            }
            let index = task.activeIndex
            if snapshot.indices.contains(index) {
                selected = snapshot[index].id
                let status = task.statusText
                if !cancelled { note = status.isEmpty ? "正在下载 · \(snapshot[index].label)" : status }
            }
        } else if type == .probe && !cancelled {
            note = "检测中 · \(task.completed) / \(snapshot.count)"
        }
        guard task.finished else { return }
        timer?.invalidate(); timer = nil
        let result = task.result
        let entries = result.items.map(Entry.init)
        operation = nil; work = nil; speed = 0
        defer { snapshot.removeAll() }
        if type == .download {
            bytes = task.received
            elapsed = task.elapsed
            note = result.message
            log = task.events + [note]
            if custom {
                let failed = Set(entries.filter { $0.latency < 0 }.map(\.id))
                editGroup({ group in
                    for i in group.entries.indices {
                        if failed.contains(group.entries[i].id) { group.entries[i].latency = -1 }
                        else if group.entries[i].id == selected && group.entries[i].latency < 0 { group.entries[i].latency = 0 }
                    }
                }, persist: false)
            }
        } else if cancelled { note = "已取消，保留上次结果。" }
        else if !result.message.isEmpty { note = result.message }
        else if type == .fetch {
            lists[category] = entries
            resetChecks()
            note = "列表已更新 · \(entries.count) 个节点"
        } else if custom {
            let times = Dictionary(uniqueKeysWithValues: entries.map { ($0.id, $0.latency) })
            editGroup({ group in
                for i in group.entries.indices {
                    if let value = times[group.entries[i].id] { group.entries[i].latency = value }
                }
            }, persist: false)
            selected = visible.first(where: { $0.latency > 0 })?.id ?? selected
            note = "检测完成 · \(entries.filter { $0.latency > 0 }.count) / \(entries.count) 条可用"
        } else {
            // Explicit HTTP and a compatibility retry can end at the same URL.
            var seen = Set<String>()
            checked[category] = entries.filter { seen.insert($0.id).inserted }
            selectFirst()
            note = "检测完成 · \(visible.count) / \(snapshot.count) 个可用节点"
        }
    }
}
