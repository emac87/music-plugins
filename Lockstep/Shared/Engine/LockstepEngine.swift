import Foundation
import Combine

public final class PlayheadClock: ObservableObject {
    @Published public var beat: Double = -1
}

/// One plugin instance's brain: what it plays, link slot, the shared pattern, and its playback kernel.
public final class LockstepEngine: ObservableObject {
    public static let allParts = "all"

    public let id = UUID().uuidString
    public let kernel = PlaybackKernel()

    @Published public private(set) var state = SharedState()
    /// "all" = every part on its own channel/port; otherwise one part's id (linked-instance setup).
    @Published public var plays: String = LockstepEngine.allParts {
        didSet { if plays != oldValue { kernel.requestFlush(); recompile(); beat() } }
    }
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
    /// True inside the container app, where all parts preview together.
    public var standalone = false
    /// Called when the parts list changes (the AU renames its MIDI outputs).
    public var onPartsChanged: (() -> Void)?

    private var tick: Timer?
    private var linkObserver: NSObjectProtocol?

    public init(standalone: Bool = false) {
        self.standalone = standalone
        var s = SharedState()
        s.settings.drumSeed = UInt64.random(in: 1...UInt64.max / 2)
        s.settings.parts = [
            Part(kind: .drums, channel: 10),
            Part(kind: .melody, channel: 1, octave: s.settings.style.profile.melodyOctave),
            Part(kind: .bass, channel: 2, octave: s.settings.style.profile.bassOctave),
        ]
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
            // Alone on the link: play everything. Joining others: take the first part nobody plays.
            let others = LinkHub.shared.livePlays(slot: linkSlot, excluding: id)
            joinLink(adopt: !others.isEmpty)
            if !others.isEmpty {
                plays = state.settings.parts.first(where: { !others.contains($0.id) && !others.contains(Self.allParts) })?.id
                    ?? state.settings.parts.first?.id ?? Self.allParts
            }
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
        LinkHub.shared.heartbeat(slot: linkSlot, id: id, plays: plays)
    }

    deinit {
        if !standalone { LinkHub.shared.leave(id: id) }
        tick?.invalidate()
        if let o = linkObserver { NotificationCenter.default.removeObserver(o) }
    }

    public var settings: Settings { state.settings }
    public var pattern: Pattern { state.pattern }
    public var parts: [Part] { state.settings.parts }
    public var playsAll: Bool { standalone || plays == Self.allParts }
    /// True when this instance sends this part's notes.
    public func sends(_ partID: String) -> Bool { playsAll || plays == partID }

    // MARK: Actions

    /// Change any setting; the pattern is rebuilt from the same seeds so knobs feel live.
    public func update(_ change: (inout Settings) -> Void, regenerate: Bool = true) {
        var s = state.settings
        let oldStyle = s.style
        let oldIDs = s.parts.map { $0.id }
        change(&s)
        if s.style != oldStyle { s.applyStyleDefaults() }
        state.settings = s
        if regenerate { state.pattern = Generator.generate(s, previous: state.pattern) }
        commit()
        if s.parts.map({ $0.id }) != oldIDs { partsChanged() }
    }

    /// Change one part's settings.
    public func updatePart(_ id: String, regenerate: Bool = false, _ change: @escaping (inout Part) -> Void) {
        update({ $0.edit(id, change) }, regenerate: regenerate)
    }

    /// New seeds for every unlocked part.
    public func generate() {
        var s = state.settings
        for i in s.parts.indices where !s.parts[i].locked { s.parts[i].seed = UInt64.random(in: 1...UInt64.max / 2) }
        if s.mainPart(.drums) == nil { s.drumSeed = UInt64.random(in: 1...UInt64.max / 2) }
        state.settings = s
        state.pattern = Generator.generate(s, previous: state.pattern)
        commit()
    }

    /// Keep most of what's there, swap in about a third of a fresh take.
    public func mutate() {
        var s = state.settings
        for i in s.parts.indices where !s.parts[i].locked { s.parts[i].seed &+= 0x51 }
        state.settings = s
        state.pattern = Generator.mutate(state.pattern, settings: s)
        commit()
    }

    // MARK: Parts list

    public var canAddPart: Bool { parts.count < Settings.maxParts }

    /// Adds a part of `kind` on a free channel; returns its id.
    @discardableResult
    public func addPart(_ kind: Role) -> String? {
        guard canAddPart else { return nil }
        var s = state.settings
        let layer = s.parts.filter { $0.kind == kind }.count
        var part = Part(kind: kind, channel: s.freeChannel(for: kind), octave: s.defaultOctave(for: kind, layer: layer))
        if kind == .drums, let main = s.mainPart(.drums) { part.drumMap = main.drumMap; part.drumMapName = main.drumMapName }
        s.parts.append(part)
        // Only the new part is generated; everything else stays exactly as it is.
        let fresh = Generator.generate(s, previous: nil)
        var p = state.pattern
        p.lanes[part.id] = fresh.lanes[part.id] ?? Lane()
        state.settings = s
        state.pattern = p
        commit()
        partsChanged()
        return part.id
    }

    public func removePart(_ id: String) {
        guard parts.count > 1 else { return }
        kernel.requestFlush()
        var s = state.settings
        s.parts.removeAll { $0.id == id }
        state.settings = s
        state.pattern.lanes[id] = nil
        if plays == id { plays = Self.allParts }
        commit()
        partsChanged()
    }

    private func partsChanged() {
        if !playsAll && settings.part(plays) == nil { plays = Self.allParts }
        onPartsChanged?()
    }

    // MARK: Editing notes

    public func toggleDrum(part id: String, step: Int, voice: DrumVoice) {
        var hits = state.pattern.hits(id)
        if hits.contains(where: { $0.step == step && $0.voice == voice }) {
            hits.removeAll { $0.step == step && $0.voice == voice }
        } else {
            hits.append(DrumHit(step: step, voice: voice, velocity: voice == .kick ? 110 : 96))
            hits.sort { ($0.step, $0.micro) < ($1.step, $1.micro) }
        }
        state.pattern.lanes[id] = Lane(hits: hits)
        commit()
    }

    /// Tap in a piano roll: removes the note under the tap or adds one.
    public func toggleNote(part id: String, step: Int, pitch: UInt8) {
        var notes = state.pattern.notes(id)
        if let i = notes.firstIndex(where: { $0.pitch == pitch && step >= $0.step && step < $0.step + $0.length }) {
            notes.remove(at: i)
        } else {
            notes.removeAll { $0.step == step }
            notes.append(MelodyNote(step: step, length: 2, pitch: pitch, velocity: 96))
            notes.sort { $0.step < $1.step }
        }
        state.pattern.lanes[id] = Lane(notes: notes)
        commit()
    }

    // MARK: Drum map + channels

    /// Set by the container app so auditions play through its preview sounds.
    public var onAudition: ((UInt8, UInt8, UInt8) -> Void)?

    public func setDrumNote(part id: String, _ v: DrumVoice, _ note: Int) {
        let maps = allDrumMaps
        updatePart(id) { p in
            while p.drumMap.count < DrumVoice.allCases.count { p.drumMap.append(Int(DrumVoice.allCases[p.drumMap.count].gmNote)) }
            p.drumMap[v.rawValue] = max(0, min(127, note))
            p.drumMapName = maps.first(where: { $0.notes == p.drumMap })?.name ?? "Custom"
        }
        audition(v, part: id)
    }

    public func applyDrumMap(part id: String, _ m: DrumMap) {
        updatePart(id) { $0.drumMap = m.notes; $0.drumMapName = m.name }
    }

    public func setChannel(part id: String, _ c: Int) {
        kernel.requestFlush()
        updatePart(id) { $0.channel = c }
    }

    /// Plays one drum sound now with the part's map and channel.
    public func audition(_ v: DrumVoice, part id: String) {
        guard let part = settings.part(id) else { return }
        let status = UInt8(0x90 | (max(1, min(16, part.channel)) - 1))
        let note = part.note(for: v)
        let port = UInt8((settings.index(of: id) ?? 0) + 1)
        if let onAudition {
            onAudition(status, note, 110)
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.3) { onAudition(status & 0x0F | 0x80, note, 0) }
        } else {
            kernel.audition(status: status, note: note, velocity: 110, port: port)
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

    public func saveDrumMap(named name: String, from id: String) {
        let n = name.trimmingCharacters(in: .whitespaces)
        guard !n.isEmpty, !DrumMap.builtIn.contains(where: { $0.name == n }) else { return }
        var maps = userDrumMaps.filter { $0.name != n }
        maps.append(DrumMap(name: n, notes: settings.part(id)?.drumMap ?? DrumMap.generalMIDI.notes))
        if let d = try? JSONEncoder().encode(maps) { defaults.set(d, forKey: Self.mapsKey) }
        updatePart(id) { $0.drumMapName = n }
    }

    public func deleteDrumMap(named name: String) {
        let maps = userDrumMaps.filter { $0.name != name }
        if let d = try? JSONEncoder().encode(maps) { defaults.set(d, forKey: Self.mapsKey) }
        objectWillChange.send()
    }

    // MARK: Plugin state (saved in the DAW project)

    private struct Saved: Codable {
        var role: Role = .drums          // older saves: the one part this instance played
        var plays: String? = nil
        var slot: String
        var state: SharedState
    }

    public func stateData() -> Data? { try? JSONEncoder().encode(Saved(role: .drums, plays: plays, slot: linkSlot, state: state)) }

    public func load(stateData d: Data) {
        guard let s = tolerantDecode(Saved.self, from: d, defaults: Saved(slot: "A", state: SharedState())) else { return }
        var st = s.state
        st.migrate()
        state = st
        // Older projects played one fixed part: keep playing that one.
        plays = s.plays ?? (st.settings.mainPart(s.role)?.id ?? Self.allParts)
        if !playsAll && st.settings.part(plays) == nil { plays = Self.allParts }
        suppressJoin = true
        linkSlot = s.slot
        suppressJoin = false
        // The project's saved pattern wins over whatever is on the link right now.
        if linkSlot != "Off" { LinkHub.shared.write(linkSlot, state: state, writer: id) }
        recompile()
        onPartsChanged?()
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
        let live = adopt ?? !LinkHub.shared.livePlays(slot: linkSlot, excluding: id).isEmpty
        if live, let existing = LinkHub.shared.read(linkSlot), existing.writer != id {
            adoptState(existing.state)
        } else {
            LinkHub.shared.write(linkSlot, state: state, writer: id)
        }
    }

    private func pullLink() {
        guard let latest = LinkHub.shared.read(linkSlot), latest.state != state else { return }
        adoptState(latest.state)
    }

    private func adoptState(_ incoming: SharedState) {
        var st = incoming
        st.migrate()
        let changed = st.settings.parts.map { $0.id } != state.settings.parts.map { $0.id }
        state = st
        recompile()
        if changed { partsChanged() }
    }

    public func recompile() {
        let len = Double(state.pattern.bars) * 4
        let ids = playsAll ? parts.map { $0.id } : [plays]
        kernel.load(EventCompiler.compile(state.pattern, settings: state.settings, parts: ids), lengthBeats: len)
    }

    /// Writes a .mid with every part and returns its URL (for drag-and-drop / sharing).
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
