import Foundation

@main
enum VerifyMac {
    static func finish(_ work: SDWork, timeout: Double = 10) -> SDResult {
        let end = ProcessInfo.processInfo.systemUptime + timeout
        while !work.finished && ProcessInfo.processInfo.systemUptime < end {
            Thread.sleep(forTimeInterval: 0.02)
        }
        precondition(work.finished, "Worker timed out")
        return work.result
    }

    static func main() {
        let base = "http://127.0.0.1:\(CommandLine.arguments[1])"
        func item(_ path: String) -> SDItem {
            let result = SDImport(base + path)
            precondition(result.message.isEmpty && result.items.count == 1)
            return result.items[0]
        }
        precondition(SDClassic().count == 3 && SDCategories().count == 12)
        precondition(SDValidate("0.1", "0", "0").isEmpty)
        precondition(!SDValidate("0", "0", "0").isEmpty)
        precondition(!SDImport("file:///tmp/sample").message.isEmpty)
        precondition(!SDImport("https://name:password@example.org/data").message.isEmpty)
        let sensitive = item("/data?token=temporary")
        precondition(!sensitive.label.contains("temporary"))
        let pair = SDImport("\(base)/data\n\(base)/data\n\(base)/repeat")
        precondition(pair.items.count == 2)
        var library = Library()
        library.groups[0].entries = pair.items.map(Entry.init)
        library.groups[0].entries[1].favorite = true
        let saved = library.snapshot().groups[0].entries
        precondition(saved.count == 1 && saved[0].favorite)
        library.groups[0].remember = true
        precondition(library.snapshot().groups[0].entries.count == 2)

        let probes = SDProbe([item("/data"), item("/short"), item("/html"), item("/redirect")], false)
        let times = finish(probes).items.map(\.latency)
        precondition(times.count == 4 && times[0] > 0 && times[1] < 0 && times[2] < 0 && times[3] > 0)
        for path in ["/deny", "/busy"] {
            let denied = SDStart([item(path)], 0, 60, "10", "0", "0")
            precondition(finish(denied).message.contains("限制请求频率"))
        }
        let rotated = SDStart([item("/missing"), item("/data")], 1, 60, "2", "0", "0.00025")
        precondition(finish(rotated).message.contains("流量上限"))
        precondition(rotated.received == 250000 && rotated.activeIndex == 1 && rotated.elapsed > 0.7)
        let timed = SDStart([item("/stall"), item("/data")], 3, 1, "5", "0", "0.0001")
        precondition(finish(timed, timeout: 5).message.contains("流量上限") && timed.activeIndex == 1)
        let change = SDStart([item("/data")], 0, 60, "0.5", "0", "0")
        Thread.sleep(forTimeInterval: 0.3)
        SDChange(change, "10", "0", "0.0005")
        precondition(finish(change).message.contains("流量上限") && change.received == 500000)
        let stopped = SDStart([item("/stall")], 0, 60, "5", "0", "0")
        Thread.sleep(forTimeInterval: 0.2)
        stopped.cancel()
        precondition(finish(stopped, timeout: 3).message.contains("手动停止"))
        print("PASS macOS bridge, links, memory-only snapshot, probes, HTTP errors, rotation, limits and cancellation")
    }
}
