import Foundation
import Combine

struct MonitorEvent: Identifiable, Hashable {
    let id = UUID()
    let kind: Int          // 0 note on, 1 note off, 2 audition
    let inChannel: Int     // 1...16
    let inNote: Int
    let outNote: Int?      // nil = dropped
    let velocity: Int
    let time: Date
}

/// Owns the C kernel and the saved Config. Shared by the AU and its SwiftUI editor.
/// All methods are for the main thread; the render thread only touches `kernel`.
final class DrumBridgeEngine: ObservableObject {
    let kernel: OpaquePointer

    @Published var config: Config { didSet { if config != oldValue { apply() } } }
    @Published private(set) var coverage: [CoverageRow] = []
    @Published private(set) var monitor: [MonitorEvent] = []       // newest first, max 40
    /// While set, the next note played on the controller is assigned to this articulation on the current device.
    @Published var learnTarget: Articulation?
    /// Bumped every time a pad is learned (the bridge flashes the sound).
    @Published private(set) var learnCount = 0
    @Published private(set) var lastLearned: Articulation?
    /// Short note shown under the brain after learning had to follow the pads to another channel.
    @Published var learnHint: String?

    // Auto-learn: the brain plays each sound in time until a pad is hit for it.
    @Published private(set) var autoLearn = false
    @Published private(set) var autoQueue: [Articulation] = []
    @Published private(set) var autoIndex = 0
    @Published private(set) var beatTick = 0
    @Published private(set) var beatInBar = 0
    var autoTarget: Articulation? { autoLearn && autoIndex < autoQueue.count ? autoQueue[autoIndex] : nil }
    private var lastBeat = Int.min
    private var autoStart = 0.0

    /// Written by the render thread: [0] tempo, [1] beat position, [2] beats per bar, [3] playing, [4] time stamp.
    let hostClock: UnsafeMutablePointer<Double> = {
        let p = UnsafeMutablePointer<Double>.allocate(capacity: 5)
        p.initialize(from: [120, 0, 4, 0, 0], count: 5)
        return p
    }()

    /// Order the brain walks through the kit.
    /// Auto-learn order = the Studio pads (01 top left → 16), then the extra sounds.
    static let kitOrder: [Articulation] = [.kick, .snare, .hihatClosed, .hihatOpen, .tom1, .tom3, .tom5, .crash1,
                                           .ride, .rideBell, .snareRimshot, .sideStick, .clap, .hihatPedal, .crash2, .china,
                                           .hihatHalf, .tom2, .tom4, .tom6, .splash]

    private var timer: Timer?
    private static let defaultsKey = "DrumBridge.defaultConfig"

    init() {
        kernel = db_kernel_create()
        if let data = UserDefaults.standard.data(forKey: Self.defaultsKey),
           let saved = try? JSONDecoder().decode(Config.self, from: data) {
            config = saved
        } else {
            config = Config()
        }
        apply()
        // The AU may be created off the main thread; the timer must live on the main run loop.
        let t = Timer(timeInterval: 1.0 / 60.0, repeats: true) { [weak self] _ in self?.poll() }
        RunLoop.main.add(t, forMode: .common)
        timer = t
    }

    deinit {
        timer?.invalidate()
        db_kernel_destroy(kernel)
        hostClock.deallocate()
    }

    var device: DeviceProfile { config.device }
    var plugin: PluginProfile { config.plugin }

    // MARK: Brains (each one is its own translator; they all run at once, one per channel)

    var canAddBrain: Bool { config.brains.count < Config.maxBrains }

    /// Adds a brain with the same maps as the current one, listening on All, and selects it.
    /// (2026-11-28, Evan: every brain starts on All; pick a channel from IN to run brains side by side.)
    func addBrain() {
        guard canAddBrain else { return }
        stopLearning()
        var b = config.brain
        b.id = UUID().uuidString
        b.channel = nil
        var c = config
        c.brains.append(b)
        c.selected = c.brains.count - 1
        config = c
    }

    func selectBrain(_ i: Int) {
        guard config.brains.indices.contains(i), i != config.brainIndex else { return }
        stopLearning()
        config.selected = i
    }

    func removeBrain(_ i: Int) {
        guard config.brains.count > 1, config.brains.indices.contains(i) else { return }
        stopLearning()
        var c = config
        let current = c.brainIndex
        c.brains.remove(at: i)
        c.selected = min(i < current ? current - 1 : current, c.brains.count - 1)
        config = c
    }

    /// nil = "All". A channel another brain already has is refused, so two brains never share one.
    func setBrainChannel(_ ch: Int?) {
        if let ch, config.channelsTakenByOthers.contains(ch) { return }
        config.brain.channel = ch
    }

    /// OUT channel of the selected brain. nil = "Same" (send on its IN channel). Brains may share an OUT channel.
    func setBrainOutChannel(_ ch: Int?) {
        config.brain.outChannel = ch
    }

    /// True when the selected brain is the one translating this input channel (1...16).
    func selectedBrainOwns(channel: Int) -> Bool {
        guard (1...16).contains(channel) else { return false }
        return config.channelOwners()[channel - 1] == config.brainIndex
    }

    /// Learning heard a pad on `channel`, which the selected brain doesn't listen to: point the brain's IN there.
    private func followPads(to channel: Int) {
        let n = config.brainIndex + 1
        if config.channelsTakenByOthers.contains(channel) {
            learnHint = "Pads are on ch \(channel), which another brain uses. Pick that brain to learn them."
            return
        }
        setBrainChannel(channel)
        learnHint = "Pads are on ch \(channel): switched brain \(n) IN to \(channel)."
        DispatchQueue.main.asyncAfter(deadline: .now() + 5) { [weak self] in self?.learnHint = nil }
    }

    private func stopLearning() {
        learnTarget = nil
        autoLearn = false
    }

    // MARK: Saving

    func stateData() -> Data? { try? JSONEncoder().encode(config) }

    func load(stateData: Data) {
        if let c = try? JSONDecoder().decode(Config.self, from: stateData) { config = c }
    }

    /// Makes the current setup what new DrumBridge instances start with.
    func saveAsDefault() {
        if let d = stateData() { UserDefaults.standard.set(d, forKey: Self.defaultsKey) }
    }

    // MARK: Compile + publish

    private func apply() {
        var t = Compiler.tables(config: config)
        db_kernel_set_tables(kernel, &t)
        coverage = Compiler.coverage(device: config.device, plugin: config.plugin)
    }

    // MARK: Editing (built-in profiles are copied to a custom one on first edit)

    @discardableResult
    func editableDevice() -> Int {
        if let i = config.customDevices.firstIndex(where: { $0.id == config.deviceID }) { return i }
        var d = config.device
        d.id = "dev.custom." + UUID().uuidString
        d.name = d.name + " (mine)"
        d.builtIn = false
        config.customDevices.append(d)
        config.deviceID = d.id
        return config.customDevices.count - 1
    }

    @discardableResult
    func editablePlugin() -> Int {
        if let i = config.customPlugins.firstIndex(where: { $0.id == config.pluginID }) { return i }
        var p = config.plugin
        p.id = "plug.custom." + UUID().uuidString
        p.name = p.name.replacingOccurrences(of: " (unverified)", with: "") + " (mine)"
        p.builtIn = false
        config.customPlugins.append(p)
        config.pluginID = p.id
        return config.customPlugins.count - 1
    }

    /// Input note (+channel, nil = any) on the current device plays `articulation`.
    func assign(_ articulation: Articulation, note: Int, channel: Int?, followsPedal: Bool = false) {
        let i = editableDevice()
        var d = config.customDevices[i]
        d.entries.removeAll { $0.note == note && $0.channel == channel }
        d.entries.append(DeviceEntry(channel: channel, note: note, articulation: articulation, followsPedal: followsPedal))
        d.entries.sort { ($0.channel ?? 0, $0.note) < ($1.channel ?? 0, $1.note) }
        config.customDevices[i] = d
    }

    /// Learned pad: this pad (note + channel) now plays `a`, replacing any other pad on that channel for `a`.
    func learn(_ a: Articulation, note: Int, channel: Int) {
        let i = editableDevice()
        config.customDevices[i].entries.removeAll { $0.articulation == a && $0.channel == channel && !$0.followsPedal }
        assign(a, note: note, channel: channel)
        lastLearned = a
        learnCount += 1
    }

    func clearPads(for a: Articulation) {
        let i = editableDevice()
        config.customDevices[i].entries.removeAll { $0.articulation == a }
    }

    /// Short label of the pad(s) that play `a` on the current device, e.g. "C1" or "C1 +2".
    func padLabel(for a: Articulation) -> String? {
        let mine = device.entries.filter { $0.articulation == a }
        guard let e = mine.first(where: { $0.channel != nil }) ?? mine.first else { return nil }
        return shortNoteName(e.note) + (mine.count > 1 ? " +\(mine.count - 1)" : "")
    }

    /// New controller preset: a copy of the current one, or empty (for learning).
    func newDevice(named name: String, empty: Bool) {
        var d = empty ? DeviceProfile(id: "", name: name, entries: []) : config.device
        d.id = "dev.custom." + UUID().uuidString
        d.name = name
        d.builtIn = false
        if empty { d.notes = "" }
        config.customDevices.append(d)
        config.deviceID = d.id
    }

    // MARK: Auto-learn

    func startAutoLearn(order: [Articulation]? = nil) {
        learnTarget = nil
        autoQueue = (order ?? Self.kitOrder).filter { Compiler.resolve($0, in: plugin) != nil }
        autoIndex = 0
        lastBeat = Int.min
        autoStart = CFAbsoluteTimeGetCurrent()
        autoLearn = !autoQueue.isEmpty
    }

    func stopAutoLearn() { autoLearn = false }

    func skipAutoLearn() { advanceAutoLearn() }

    func jumpAutoLearn(to a: Articulation) {
        if let i = autoQueue.firstIndex(of: a) { autoIndex = i } else { autoQueue.insert(a, at: autoIndex) }
        lastBeat = Int.min
    }

    private func advanceAutoLearn() {
        autoIndex += 1
        if autoIndex >= autoQueue.count { autoLearn = false }
    }

    /// Current beat: follows the host while it plays, otherwise free-runs at the host tempo (120 if unknown).
    private func clockBeat() -> (beat: Double, perBar: Int) {
        let tempo = hostClock[0] > 20 && hostClock[0] < 400 ? hostClock[0] : 120
        let perBar = max(1, min(16, Int(hostClock[2])))
        let now = CFAbsoluteTimeGetCurrent()
        if hostClock[3] > 0.5, now - hostClock[4] < 0.5 {
            return (hostClock[1] + (now - hostClock[4]) * tempo / 60, perBar)
        }
        return ((now - autoStart) * tempo / 60, perBar)
    }

    private func tickAutoLearn() {
        guard let target = autoTarget else { return }
        let (b, perBar) = clockBeat()
        let whole = Int(floor(b))
        guard whole != lastBeat else { return }
        lastBeat = whole
        beatInBar = ((whole % perBar) + perBar) % perBar
        beatTick &+= 1
        if let r = Compiler.resolve(target, in: plugin) {
            audition(note: r.note, velocity: beatInBar == 0 ? 120 : 90)
        }
    }

    func removeInput(note: Int, channel: Int?) {
        let i = editableDevice()
        config.customDevices[i].entries.removeAll { $0.note == note && $0.channel == channel }
    }

    /// Plugin plays `articulation` on `note` (nil = plugin doesn't have it).
    func setPluginNote(_ articulation: Articulation, note: Int?) {
        let i = editablePlugin()
        config.customPlugins[i].map[articulation] = note
    }

    func setPluginVerified(_ verified: Bool) {
        let i = editablePlugin()
        config.customPlugins[i].verified = verified
    }

    func renameDevice(_ name: String) { let i = editableDevice(); config.customDevices[i].name = name }
    func renamePlugin(_ name: String) { let i = editablePlugin(); config.customPlugins[i].name = name }

    func deleteCustomDevice(id: String) {
        var c = config
        c.customDevices.removeAll { $0.id == id }
        for i in c.brains.indices where c.brains[i].deviceID == id { c.brains[i].deviceID = Presets.keyLabEssential49mk2.id }
        config = c
    }

    func deleteCustomPlugin(id: String) {
        var c = config
        c.customPlugins.removeAll { $0.id == id }
        for i in c.brains.indices where c.brains[i].pluginID == id { c.brains[i].pluginID = Presets.generalMIDIPlugin.id }
        config = c
    }

    // MARK: Sharing profiles as text

    func exportDeviceJSON() -> String { json(config.device) }
    func exportPluginJSON() -> String { json(config.plugin) }

    /// Adds a pasted device or plugin profile. Returns false if the text isn't one.
    @discardableResult
    func importJSON(_ text: String) -> Bool {
        guard let data = text.data(using: .utf8) else { return false }
        if var d = try? JSONDecoder().decode(DeviceProfile.self, from: data) {
            d.id = "dev.custom." + UUID().uuidString; d.builtIn = false
            config.customDevices.append(d); config.deviceID = d.id
            return true
        }
        if var p = try? JSONDecoder().decode(PluginProfile.self, from: data) {
            p.id = "plug.custom." + UUID().uuidString; p.builtIn = false
            config.customPlugins.append(p); config.pluginID = p.id
            return true
        }
        return false
    }

    private func json<T: Encodable>(_ v: T) -> String {
        let enc = JSONEncoder()
        enc.outputFormatting = [.prettyPrinted, .sortedKeys]
        return (try? enc.encode(v)).flatMap { String(data: $0, encoding: .utf8) } ?? ""
    }

    // MARK: Audition

    /// Plays a note straight into the plugin (needs Logic playing or the track record-armed / selected so audio runs).
    /// Goes out on the selected brain's channel (channel 10 when it keeps the incoming channel).
    func audition(note: Int, velocity: Int = 100) {
        let ch = UInt8(clamping: (config.sendChannel(of: config.brain) ?? 10) - 1)
        db_kernel_audition(kernel, ch, UInt8(clamping: note), UInt8(clamping: velocity), 1)
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.25) { [kernel] in
            db_kernel_audition(kernel, ch, UInt8(clamping: note), 0, 0)
        }
    }

    // MARK: Activity

    private func poll() {
        if autoLearn { tickAutoLearn() }
        var buf = [DBEvent](repeating: DBEvent(), count: 64)
        let n = Int(buf.withUnsafeMutableBufferPointer { db_kernel_read_events(kernel, $0.baseAddress, 64) })
        guard n > 0 else { return }
        var new: [MonitorEvent] = []
        for e in buf[0..<n] {
            let ev = MonitorEvent(kind: Int(e.kind), inChannel: Int(e.inChannel) + 1, inNote: Int(e.inNote),
                                  outNote: e.outNote == UInt8(DB_ROUTE_DROP) ? nil : Int(e.outNote),
                                  velocity: Int(e.velocity), time: Date())
            // Learning listens to pads on the selected brain's channel. With "Learn follows my pads" on, a pad
            // on a channel this brain doesn't hear is learned too, and the brain's IN moves to that channel.
            if (ev.kind == 0 || ev.kind == 3), (learnTarget != nil || autoTarget != nil),
               !selectedBrainOwns(channel: ev.inChannel), config.settings.learnFollowsPads {
                followPads(to: ev.inChannel)
            }
            if (ev.kind == 0 || ev.kind == 3), selectedBrainOwns(channel: ev.inChannel) {
                // Pads usually sit on their own channel (KeyLab: 10); keep it so keys and pads don't collide.
                if let target = learnTarget {
                    learnTarget = nil
                    learn(target, note: ev.inNote, channel: ev.inChannel)
                } else if let target = autoTarget {
                    learn(target, note: ev.inNote, channel: ev.inChannel)
                    advanceAutoLearn()
                    lastBeat = Int.min
                }
            }
            if ev.kind != 1 { new.append(ev) }
        }
        if !new.isEmpty { monitor = Array((new.reversed() + monitor).prefix(40)) }
    }
}
