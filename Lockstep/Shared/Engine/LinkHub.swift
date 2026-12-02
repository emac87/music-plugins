import Foundation

/// Shares one SharedState between Lockstep instances on the same link slot (A–D).
/// Same process: an in-memory table + NotificationCenter. Separate processes: an App Group
/// file + a Darwin notification. Either path alone is enough to keep a pair in step.
public final class LinkHub {
    public static let shared = LinkHub()
    public static let slots = ["Off", "A", "B", "C", "D"]

    #if os(macOS)
    public static let groupID = "4YRKXPJ3P5.com.emac.lockstep"
    #else
    public static let groupID = "group.com.emac.lockstep"
    #endif

    private struct Envelope: Codable { var writer: String; var state: SharedState }
    private var memory: [String: Envelope] = [:]
    private let lock = NSLock()
    private var observed = Set<String>()

    static let localNote = Notification.Name("LockstepLinkChanged")

    private lazy var folder: URL? = {
        guard let c = FileManager.default.containerURL(forSecurityApplicationGroupIdentifier: Self.groupID) else { return nil }
        let u = c.appendingPathComponent("Links", isDirectory: true)
        try? FileManager.default.createDirectory(at: u, withIntermediateDirectories: true)
        return u
    }()

    public var usesAppGroup: Bool { folder != nil }

    private func file(_ slot: String) -> URL? { folder?.appendingPathComponent("link_\(slot).json") }
    private func darwinName(_ slot: String) -> String { "com.emac.lockstep.link.\(slot)" }

    /// Latest state on a slot, from memory or disk.
    public func read(_ slot: String) -> (writer: String, state: SharedState)? {
        lock.lock(); let m = memory[slot]; lock.unlock()
        var best = m
        if let u = file(slot), let d = try? Data(contentsOf: u), let e = tolerantDecode(Envelope.self, from: d, defaults: Envelope(writer: "", state: SharedState())) {
            if best == nil || e.state.revision > best!.state.revision { best = e }
        }
        return best.map { ($0.writer, $0.state) }
    }

    public func write(_ slot: String, state: SharedState, writer: String) {
        guard slot != "Off" else { return }
        let env = Envelope(writer: writer, state: state)
        lock.lock(); memory[slot] = env; lock.unlock()
        if let u = file(slot), let d = try? JSONEncoder().encode(env) { try? d.write(to: u, options: .atomic) }
        NotificationCenter.default.post(name: Self.localNote, object: slot, userInfo: ["writer": writer])
        let center = CFNotificationCenterGetDarwinNotifyCenter()
        CFNotificationCenterPostNotification(center, CFNotificationName(darwinName(slot) as CFString), nil, nil, true)
    }

    // MARK: Presence (which live instances sit on a slot, and what they play)

    private var presence: [String: (slot: String, plays: String, time: Date)] = [:]
    private lazy var presenceFolder: URL? = {
        guard let f = folder?.deletingLastPathComponent().appendingPathComponent("Presence", isDirectory: true) else { return nil }
        try? FileManager.default.createDirectory(at: f, withIntermediateDirectories: true)
        return f
    }()

    /// Called every couple of seconds by each live instance.
    /// `plays` is "all" or a part id (no underscores).
    public func heartbeat(slot: String, id: String, plays: String) {
        lock.lock(); presence[id] = (slot, plays, Date()); lock.unlock()
        guard let f = presenceFolder else { return }
        let fm = FileManager.default
        // One small file per instance; its name carries slot and what it plays, its date is the heartbeat.
        if let old = try? fm.contentsOfDirectory(atPath: f.path) {
            for name in old where name.hasSuffix("_\(id)") || name.contains("_\(id)_") {
                if name != "\(slot)_\(plays)_\(id)" { try? fm.removeItem(at: f.appendingPathComponent(name)) }
            }
        }
        let u = f.appendingPathComponent("\(slot)_\(plays)_\(id)")
        if fm.fileExists(atPath: u.path) {
            try? fm.setAttributes([.modificationDate: Date()], ofItemAtPath: u.path)
        } else {
            fm.createFile(atPath: u.path, contents: Data())
        }
    }

    public func leave(id: String) {
        lock.lock(); presence[id] = nil; lock.unlock()
        guard let f = presenceFolder, let names = try? FileManager.default.contentsOfDirectory(atPath: f.path) else { return }
        for n in names where n.hasSuffix("_\(id)") { try? FileManager.default.removeItem(at: f.appendingPathComponent(n)) }
    }

    /// What other instances seen on `slot` in the last few seconds play ("all" or part ids).
    public func livePlays(slot: String, excluding id: String) -> [String] {
        let cutoff = Date().addingTimeInterval(-6)
        var roles: [String] = []
        lock.lock()
        for (k, v) in presence where k != id && v.slot == slot && v.time > cutoff { roles.append(v.plays) }
        lock.unlock()
        guard let f = presenceFolder, let names = try? FileManager.default.contentsOfDirectory(atPath: f.path) else { return roles }
        for n in names {
            let parts = n.split(separator: "_", maxSplits: 2).map(String.init)
            guard parts.count == 3, parts[0] == slot, parts[2] != id else { continue }
            let r = parts[1]
            let u = f.appendingPathComponent(n)
            let date = (try? FileManager.default.attributesOfItem(atPath: u.path)[.modificationDate] as? Date) ?? .distantPast
            if date > cutoff { roles.append(r) }
            else if date < Date().addingTimeInterval(-120) { try? FileManager.default.removeItem(at: u) }
        }
        return roles
    }

    /// Re-posts cross-process changes as local notifications (registered once per slot).
    public func observe(_ slot: String) {
        guard slot != "Off" else { return }
        lock.lock(); let isNew = observed.insert(slot).inserted; lock.unlock()
        guard isNew else { return }
        let center = CFNotificationCenterGetDarwinNotifyCenter()
        let name = darwinName(slot) as CFString
        CFNotificationCenterAddObserver(center, Unmanaged.passUnretained(self).toOpaque(), { _, _, cfName, _, _ in
            guard let cf = cfName else { return }
            let n = cf.rawValue as String
            let slot = String(n.split(separator: ".").last ?? "")
            DispatchQueue.main.async {
                NotificationCenter.default.post(name: LinkHub.localNote, object: slot, userInfo: ["writer": "darwin"])
            }
        }, name, nil, .deliverImmediately)
    }
}
