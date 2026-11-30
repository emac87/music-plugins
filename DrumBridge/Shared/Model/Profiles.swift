import Foundation

/// One pad/key on a controller: which note (and optionally channel) plays which sound.
struct DeviceEntry: Codable, Hashable, Identifiable {
    var channel: Int?            // 1...16, nil = any channel
    var note: Int                // 0...127
    var articulation: Articulation
    var followsPedal = false     // hi-hat pad whose sound depends on the pedal (closed / half / open)
    var label: String?           // e.g. "Pad 1 (Bank A)"

    var id: String { "\(channel ?? 0)-\(note)" }
}

/// A controller, kit or pad device, described once against the DrumBridge standard.
struct DeviceProfile: Codable, Hashable, Identifiable {
    var id: String
    var name: String
    var builtIn = false
    var notes: String = ""
    var entries: [DeviceEntry]
    var pedalCC: Int? = 4        // hi-hat pedal controller the device sends (nil = none)
    var closedAt = 90            // pedal value >= this = closed
    var halfAt = 40              // pedal value >= this = half open, below = open

    func entry(channel: Int?, note: Int) -> DeviceEntry? {
        entries.first { $0.note == note && $0.channel == channel }
    }
}

/// A drum plugin or kit: which note plays each sound.
struct PluginProfile: Codable, Hashable, Identifiable {
    var id: String
    var name: String
    var builtIn = false
    var verified = false
    var notes: String = ""
    var map: [Articulation: Int]
    var pedalCC: Int? = 4        // where the plugin wants the hi-hat pedal (nil = swallow it)
}

struct Settings: Codable, Hashable {
    var velocityCurve: Double = 0    // -1 softer ... 0 linear ... +1 louder
    var minVelocity: Int = 1
    // These two only apply to a brain whose own channel is "All" (see Brain.channel).
    var outputChannel: Int? = nil    // 1...16, nil = keep the incoming channel
    var inputChannel: Int? = nil     // 1...16, nil = translate every channel
    var passUnmapped = true          // notes the device profile doesn't list: pass them through, or drop them
    /// 2026-11-28 (Evan): while learning, a pad hit on a channel the selected brain doesn't hear is still
    /// learned, and the brain's IN switches to that channel. Off = only learn on the brain's own IN channel.
    var learnFollowsPads = true
}

extension Settings {
    enum CodingKeys: String, CodingKey {
        case velocityCurve, minVelocity, outputChannel, inputChannel, passUnmapped, learnFollowsPads
    }
    // Hand-written so projects saved before a setting existed still load (missing keys keep their defaults).
    init(from decoder: Decoder) throws {
        self.init()
        let c = try decoder.container(keyedBy: CodingKeys.self)
        velocityCurve = try c.decodeIfPresent(Double.self, forKey: .velocityCurve) ?? velocityCurve
        minVelocity = try c.decodeIfPresent(Int.self, forKey: .minVelocity) ?? minVelocity
        outputChannel = try c.decodeIfPresent(Int.self, forKey: .outputChannel)
        inputChannel = try c.decodeIfPresent(Int.self, forKey: .inputChannel)
        passUnmapped = try c.decodeIfPresent(Bool.self, forKey: .passUnmapped) ?? passUnmapped
        learnFollowsPads = try c.decodeIfPresent(Bool.self, forKey: .learnFollowsPads) ?? learnFollowsPads
    }
}

/// One brain = one translator: a controller map, the plugin map it plays, and the channel it works on.
/// All brains run at the same time (2026-11-23).
struct Brain: Codable, Hashable, Identifiable {
    var id = UUID().uuidString
    var deviceID: String = Presets.keyLabEssential49mk2.id
    var pluginID: String = Presets.generalMIDIPlugin.id
    /// IN: 1...16 = listen on this channel. nil = "All": every channel no other brain has
    /// (then Settings.inputChannel applies, as before brains existed).
    var channel: Int? = nil
    /// OUT (2026-11-27, Evan: separate IN and OUT menus): 1...16 = send on this channel.
    /// nil = "Same": send on the IN channel (or, when IN is All, Settings.outputChannel / keep the incoming one).
    var outChannel: Int? = nil
}

/// Everything saved with a Logic project (AU state).
struct Config: Codable, Hashable {
    static let maxBrains = 8

    var brains: [Brain] = [Brain()]
    var selected = 0                 // the brain shown on the pads and edited by the menus
    var customDevices: [DeviceProfile] = []
    var customPlugins: [PluginProfile] = []
    var settings = Settings()

    init() {}

    // MARK: The selected brain (what the editor shows)

    var brainIndex: Int { min(max(selected, 0), brains.count - 1) }
    var brain: Brain {
        get { brains[brainIndex] }
        set { brains[brainIndex] = newValue }
    }
    var deviceID: String {
        get { brain.deviceID }
        set { brain.deviceID = newValue }
    }
    var pluginID: String {
        get { brain.pluginID }
        set { brain.pluginID = newValue }
    }

    var allDevices: [DeviceProfile] { Presets.devices + customDevices }
    var allPlugins: [PluginProfile] { Presets.plugins + customPlugins }
    var device: DeviceProfile { device(of: brain) }
    var plugin: PluginProfile { plugin(of: brain) }
    func device(of b: Brain) -> DeviceProfile { allDevices.first { $0.id == b.deviceID } ?? Presets.keyLabEssential49mk2 }
    func plugin(of b: Brain) -> PluginProfile { allPlugins.first { $0.id == b.pluginID } ?? Presets.generalMIDIPlugin }

    // MARK: Channels

    /// Channel a brain listens on (1...16), nil = every channel nobody else has.
    func listenChannel(of b: Brain) -> Int? { b.channel ?? settings.inputChannel }
    /// Channel a brain sends on (1...16), nil = keep the incoming channel.
    func sendChannel(of b: Brain) -> Int? { b.outChannel ?? b.channel ?? settings.outputChannel }

    /// Which brain (index) translates each input channel (index 0...15), nil = nobody: the channel passes untouched.
    /// One brain per channel, so nothing is ever translated twice. A fixed channel beats "All";
    /// if two brains ask for the same channel, the selected one gets it, then the lower number.
    func channelOwners() -> [Int?] {
        var owners = [Int?](repeating: nil, count: 16)
        let order = [brainIndex] + brains.indices.filter { $0 != brainIndex }
        for i in order {
            if let c = listenChannel(of: brains[i]), (1...16).contains(c), owners[c - 1] == nil { owners[c - 1] = i }
        }
        if let any = order.first(where: { listenChannel(of: brains[$0]) == nil }) {
            for c in 0..<16 where owners[c] == nil { owners[c] = any }
        }
        return owners
    }

    /// Channels (1...16) taken by brains other than the selected one.
    var channelsTakenByOthers: Set<Int> {
        Set(brains.indices.filter { $0 != brainIndex }.compactMap { brains[$0].channel })
    }

    // MARK: Saving (reads projects saved before brains existed: one deviceID / pluginID at the top level)

    private enum CodingKeys: String, CodingKey {
        case brains, selected, customDevices, customPlugins, settings, deviceID, pluginID
    }

    init(from decoder: Decoder) throws {
        let c = try decoder.container(keyedBy: CodingKeys.self)
        customDevices = try c.decodeIfPresent([DeviceProfile].self, forKey: .customDevices) ?? []
        customPlugins = try c.decodeIfPresent([PluginProfile].self, forKey: .customPlugins) ?? []
        settings = try c.decodeIfPresent(Settings.self, forKey: .settings) ?? Settings()
        if let b = try c.decodeIfPresent([Brain].self, forKey: .brains), !b.isEmpty {
            brains = Array(b.prefix(Self.maxBrains))
            let sel = try c.decodeIfPresent(Int.self, forKey: .selected) ?? 0
            selected = min(max(sel, 0), brains.count - 1)
        } else {
            var b = Brain()
            if let d = try c.decodeIfPresent(String.self, forKey: .deviceID) { b.deviceID = d }
            if let p = try c.decodeIfPresent(String.self, forKey: .pluginID) { b.pluginID = p }
            brains = [b]
            selected = 0
        }
    }

    func encode(to encoder: Encoder) throws {
        var c = encoder.container(keyedBy: CodingKeys.self)
        try c.encode(brains, forKey: .brains)
        try c.encode(selected, forKey: .selected)
        try c.encode(customDevices, forKey: .customDevices)
        try c.encode(customPlugins, forKey: .customPlugins)
        try c.encode(settings, forKey: .settings)
    }
}
