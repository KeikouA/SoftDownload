import Foundation
import CryptoKit
import Security

struct Entry: Codable, Identifiable {
    var label: String
    var address: String
    var kind: Int
    var favorite = false
    var latency = 0
    var id: String { address }

    init(_ item: SDItem) {
        label = item.label
        address = item.address
        kind = item.kind
        latency = item.latency
    }

    var item: SDItem {
        let value = SDItem()
        value.label = label
        value.address = address
        value.kind = kind
        return value
    }
}

struct LinkGroup: Codable, Identifiable {
    var id = UUID()
    var name = "默认分组"
    var entries: [Entry] = []
    var mode = 0
    var interval = "60"
    var remember = false
}

struct Library: Codable {
    var groups = [LinkGroup()]
    var favorites: [Entry] = []

    private enum Failure: Error { case unavailable }
    private static func location() throws -> URL {
        let base = try FileManager.default.url(for: .applicationSupportDirectory,
            in: .userDomainMask, appropriateFor: nil, create: true)
        return base.appendingPathComponent("SoftDownload/library.bin")
    }

    // Never generate a replacement key if the existing file cannot be opened.
    private static func key(create: Bool) throws -> SymmetricKey {
        let query: [String: Any] = [
            kSecClass as String: kSecClassGenericPassword,
            kSecAttrService as String: "com.keikoua.SoftDownload",
            kSecAttrAccount as String: "library-v1"
        ]
        var read = query
        read[kSecReturnData as String] = true
        var result: CFTypeRef?
        let code = SecItemCopyMatching(read as CFDictionary, &result)
        if code == errSecSuccess, let data = result as? Data, data.count == 32 {
            return SymmetricKey(data: data)
        }
        guard code == errSecItemNotFound && create else { throw Failure.unavailable }
        let value = SymmetricKey(size: .bits256)
        var add = query
        add[kSecValueData as String] = value.withUnsafeBytes { Data($0) }
        add[kSecAttrAccessible as String] = kSecAttrAccessibleWhenUnlockedThisDeviceOnly
        guard SecItemAdd(add as CFDictionary, nil) == errSecSuccess else { throw Failure.unavailable }
        return value
    }

    static func load() throws -> Library {
        let path = try location()
        guard FileManager.default.fileExists(atPath: path.path) else { return Library() }
        let box = try AES.GCM.SealedBox(combined: Data(contentsOf: path))
        let data = try AES.GCM.open(box, using: key(create: false))
        let library = try JSONDecoder().decode(Library.self, from: data)
        guard (1...32).contains(library.groups.count), library.favorites.count <= 128,
              library.groups.allSatisfy({ (0...3).contains($0.mode) && $0.entries.count <= 128 })
        else { throw Failure.unavailable }
        return library
    }

    func snapshot() -> Library {
        var safe = self
        for i in safe.groups.indices {
            if !safe.groups[i].remember {
                safe.groups[i].entries.removeAll { !$0.favorite }
            }
            for j in safe.groups[i].entries.indices { safe.groups[i].entries[j].latency = 0 }
        }
        for i in safe.favorites.indices { safe.favorites[i].latency = 0 }
        return safe
    }

    func save() throws {
        let path = try Self.location()
        let manager = FileManager.default
        let data = try JSONEncoder().encode(snapshot())
        let key = try Self.key(create: !manager.fileExists(atPath: path.path))
        guard let sealed = try AES.GCM.seal(data, using: key).combined else { throw Failure.unavailable }
        try manager.createDirectory(at: path.deletingLastPathComponent(), withIntermediateDirectories: true)
        try sealed.write(to: path, options: .atomic)
    }
}
