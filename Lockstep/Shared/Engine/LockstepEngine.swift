import Foundation
import Combine

public final class PlayheadClock: ObservableObject {
    @Published public var beat: Double = -1
}

/// One plugin instance's brain: role, link slot, the shared pattern, and its playback kernel.
public final class LockstepEngine: ObservableObject {
    public let id = UUID().uuidString
    public let kernel = PlaybackKernel()

    @Published public private(set) var state = SharedState()
    @Published public var role: Role = .drums { didSet { if role != oldValue { kernel.requestFlush(); recompile(); beat() } } }
    @Published public var linkSlot: String = "A" {
        didSet {
            guard linkSlot != oldValue else { return }
            if suppressJoin { LinkHub.shared.observe(linkSlot) } else { joinLink() }
            beat()
        }
    }
    private var suppressJoin = false
    /// Playhead lives in its own object so the editor doesn't redraw 30×/s.
    public let clock = PlayheadClock()
    @Published public private(set) var hostTempo: Double = 120
    /// True inside the container app, where both parts preview together.
    public var standalone = false

    private var tick: Timer?
    private var linkObserver: NSObjectProtocol?

    public init(standalone: Bool = false) {
        self.standalone = standalone
        var s = SharedState()
        s.settings.drumSeed = UInt64.random(in: 1...UInt64.max / 2)
        s.settings.melodySeed = UInt64.random(in: 1...UInt64.max / 2)
        s.settings.bassSeed = UInt64.random(in: 1...UInt64.max / 2)
        s.pattern = Generator.generate(s.settings, previous: nil)
        state = s
        linkObserver = NotificationCenter.default.addObserver(forName: LinkHub.localNote, object: nil, queue: .main) { [weak self] n in
            guard let self, let slot = n.object as? String, slot == self.linkSlot,
                  (n.userInfo?["writer"] as? String) != self.id else { return }
            self.pullLink()
        }
        if standalone {
            recompile()
        } else {
            // A newcomer takes the first part nobody live on the link is playing: Drums, then Melody, then Bass.
            let others = LinkHub.shared.liveRoles(slot: linkSlot, excluding: id)
            if let free = Role.allCases.first(where: { !others.contains($0) }) { role = free }
            joinLink(adopt: !others.isEmpty)
            recompile()
        }
        let start = { [weak self] in
            guard let self else { return }
            var n = 0
            self.tick = Timer.scheduledTimer(withTimeInterval: 1.0 / 30, repeats: true) { [weak self] _ in
                guard let self else { return }
                let p = self.kernel.playheadBeat
                if abs(p - self.clock.beat) > 0.001 { self.clock.beat = p }
                n += 1
                if n % 60 == 0 { self.beat() }
            }
            self.beat()
        }
        if Thread.isMainThread { start() } else { DispatchQueue.main.async(execute: start) }
    }

    private func beat() {
        guard !standalone else { return }
        LinkHub.shared.heartbeat(slot: linkSlot, id: id, role: role)
    }

    deinit {
        if !standalone { LinkHub.shared.leave(id: id) }
        tick?.invalidate()
        if let o = linkObserver { NotificationCenter.default.removeObserver(o) }
    }

    public var settings: Settings { state.settings }
    public var pattern: Pattern { state.pattern }

    // MARK: Actions

    /// Change any setting; the pattern is rebuilt from the same seeds so knobs feel live.
    public func update(_ change: (inout Settings) -> Void, regenerate: Bool = true) {
        var s = state.settings
        let oldStyle = s.style
        change(&s)
        if s.style != oldStyle { s.applyStyleDefaults() }
        state.settings = s
        if regenerate { state.pattern = Generator.generate(s, previous: state.pattern) }
        commit()
    }

    /// New seeds for every unlocked part.
    public func generate() {
        var s = state.settings
        if !s.lockDrums { s.drumSeed = UInt64.random(in: 1...UInt64.max / 2) }
        if !s.lockMelody { s.melodySeed = UInt64.random(in: 1...UInt64.max / 2) }
        if !s.lockBass { s.bassSeed = UInt64.random(in: 1...UInt64.max / 2) }
        state.settings = s
        state.pattern = Generator.generate(s, previous: state.pattern)
        commit()
    }

    /// Keep most of what's there, swap in about a third of a fresh take.
    public func mutate() {
        var s = state.settings
        if !s.lockDrums { s.drumSeed &+= 0x51 }
        if !s.lockMelody { s.melodySeed &+= 0x51 }
        if !s.lockBass { s.bassSeed &+= 0x51 }
        state.settings = s
        state.pattern = Generator.mutate(state.pattern, settings: s)
        commit()
    }

    public func toggleDrum(step: Int, voice: DrumVoice) {
        var p = state.pattern
        if p.drums.contains(where: { $0.step == step && $0.voice == voice }) {
            p.drums.removeAll { $0.step == step && $0.voice == voice }
        } else {
            p.drums.append(DrumHit(step: step, voice: voice, velocity: voice == .kick ? 110 : 96))
            p.drums.sort { ($0.step, $0.micro) < ($1.step, $1.micro) }
        }
        state.pattern = p
        commit()
    }

    /// Tap in a piano roll: removes the note under the tap or adds one (melody or bass).
    public func toggleNote(step: Int, pitch: UInt8, part: Role = .melody) {
        var p = state.pattern
        var notes = part == .bass ? p.bass : p.melody
        if let i = notes.firstIndex(where: { $0.pitch == pitch && step >= $0.step && step < $0.step + $0.length }) {
            notes.remove(at: i)
        } else {
            notes.removeAll { $0.step == step }
            notes.append(MelodyNote(step: step, length: 2, pitch: pitch, velocity: 96))
            notes.sort { $0.step < $1.step }
        }
        if part == .bass { p.bass = notes } else { p.melody = notes }
        state.pattern = p
        commit()
    }

    // MARK: Drum map + channels

    /// Set by the container app so auditions play through its preview sounds.
    public var onAudition: ((UInt8, UInt8, UInt8) -> Void)?

    public func setDrumNote(_ v: DrumVoice, _ note: Int) {
        update({ s in
            while s.drumMap.count < DrumVoice.allCases.count { s.drumMap.append(Int(DrumVoice.allCases[s.drumMap.count].gmNote)) }
            s.drumMap[v.rawValue] = max(0, min(127, note))
            if let m = self.allDrumMaps.first(where: { $0.notes == s.drumMap }) { s.drumMapName = m.name } else { s.drumMapName = "Custom" }
        }, regenerate: false)
        audition(v)
    }

    public func applyDrumMap(_ m: DrumMap) {
        update({ $0.drumMap = m.notes; $0.drumMapName = m.name }, regenerate: false)
    }

    public func setChannel(_ r: Role, _ c: Int) {
        kernel.requestFlush()
        update({ $0.setChannel(r, c) }, regenerate: false)
    }

    /// Plays one drum sound now with the current map and channel.
    public func audition(_ v: DrumVoice) {
        let s = state.settings
        let status = UInt8(0x90 | (max(1, min(16, s.drumChannel)) - 1))
        let note = s.note(for: v)
        if let onAudition {
            onAudition(status, note, 110)
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.3) { onAudition(status & 0x0F | 0x80, note, 0) }
        } else {
            kernel.audition(status: status, note: note, velocity: 110)
        }
    }

    // User drum maps live on this device (shared by every Lockstep copy that can see the App Group).
    private static let mapsKey = "lockstep.userDrumMaps"
    private var defaults: UserDefaults { UserDefaults(suiteName: LinkHub.groupID) ?? .standard }
    public var userDrumMaps: [DrumMap] {
        guard let d = defaults.data(forKey: Self.mapsKey), let m = try? JSONDecoder().decode([DrumMap].self, from: d) else { return [] }
        return m
    }
    public var allDrumMaps: [DrumMap] { DrumMap.builtIn + userDrumMaps }

    public func saveDrumMap(named name: String) {
        let n = name.trimmingCharacters(in: .whitespaces)
        guard !n.isEmpty, !DrumMap.builtIn.contains(where: { $0.name == n }) else { return }
        var maps = userDrumMaps.filter { $0.name != n }
        maps.append(DrumMap(name: n, notes: state.settings.drumMap))
        if let d = try? JSONEncoder().encode(maps) { defaults.set(d, forKey: Self.mapsKey) }
        update({ $0.drumMapName = n }, regenerate: false)
    }

    public func deleteDrumMap(named name: String) {
        let maps = userDrumMaps.filter { $0.name != name }
        if let d = try? JSONEncoder().encode(maps) { defaults.set(d, forKey: Self.mapsKey) }
        objectWillChange.send()
    }

    // MARK: Plugin state (saved in the DAW project)

    private struct Saved: Codable { var role: Role; var slot: String; var state: SharedState }

    public func stateData() -> Data? { try? JSONEncoder().encode(Saved(role: role, slot: linkSlot, state: state)) }

    public func load(stateData d: Data) {
        guard let s = tolerantDecode(Saved.self, from: d, defaults: Saved(role: .drums, slot: "A", state: SharedState())) else { return }
        state = s.state
        role = s.role
        suppressJoin = true
        linkSlot = s.slot
        suppressJoin = false
        // The project's saved pattern wins over whatever is on the link right now.
        if linkSlot != "Off" { LinkHub.shared.write(linkSlot, state: state, writer: id) }
        recompile()
    }

    // MARK: Host clock (render thread writes, UI reads)

    public func noteTempo(_ t: Double) { if t > 0 && abs(t - hostTempo) > 0.01 { DispatchQueue.main.async { self.hostTempo = t } } }

    // MARK: Plumbing

    private func commit() {
        state.revision += 1
        if linkSlot != "Off" { LinkHub.shared.write(linkSlot, state: state, writer: id) }
        recompile()
    }

    /// Joining a slot: adopt its pattern if someone live is already there, otherwise publish ours.
    private func joinLink(adopt: Bool? = nil) {
        guard linkSlot != "Off" else { return }
        LinkHub.shared.observe(linkSlot)
        let live = adopt ?? !LinkHub.shared.liveRoles(slot: linkSlot, excluding: id).isEmpty
        if live, let existing = LinkHub.shared.read(linkSlot), existing.writer != id {
            state = existing.state
            recompile()
        } else {
            LinkHub.shared.write(linkSlot, state: state, writer: id)
        }
    }

    private func pullLink() {
        guard let latest = LinkHub.shared.read(linkSlot), latest.state != state else { return }
        state = latest.state
        recompile()
    }

    public func recompile() {
        let len = Double(state.pattern.bars) * 4
        if standalone {
            var ev: [TimedEvent] = []
            for r in Role.allCases { ev += EventCompiler.compile(state.pattern, settings: state.settings, role: r) }
            ev.sort { (a: TimedEvent, b: TimedEvent) -> Bool in
                if a.beat != b.beat { return a.beat < b.beat }
                return (a.status & 0xF0) < (b.status & 0xF0)
            }
            kernel.load(ev, lengthBeats: len)
        } else {
            kernel.load(EventCompiler.compile(state.pattern, settings: state.settings, role: role), lengthBeats: len)
        }
    }

    /// Writes a .mid with both parts and returns its URL (for drag-and-drop / sharing).
    public func exportMIDI(loops: Int = 1) -> URL? {
        let tempo = hostTempo
        let name = "Lockstep \(state.settings.style.title) \(noteNames[state.settings.root]) \(Int(tempo.rounded()))bpm.mid"
        let url = FileManager.default.temporaryDirectory.appendingPathComponent(name)
        do {
            try MIDIFileWriter.data(state.pattern, settings: state.settings, tempo: tempo, loops: loops).write(to: url, options: .atomic)
            return url
        } catch { return nil }
    }
}
