import Foundation
import Combine

public final class PlayheadClock: ObservableObject {
    @Published public var beat: Double = -1
}

/// One instance's brain: the settings, the composed piece, frozen (locked) parts and the playback kernel.
public final class OvertureEngine: ObservableObject {
    public let kernel = PlaybackKernel()
    public let clock = PlayheadClock()

    @Published public private(set) var settings = Settings()
    @Published public private(set) var piece = Piece.empty
    @Published public private(set) var revision = 0
    @Published public private(set) var hostTempo: Double = 120
    public let standalone: Bool

    /// Locked parts keep exactly these notes (and the roles shown for them) until unlocked.
    private var frozen: [PartID: (notes: [Note], roles: [Role])] = [:]
    private var tick: Timer?

    struct Saved: Codable {
        var settings: Settings
        var frozen: [String: [Note]]
        var frozenRoles: [String: [Role]]
    }

    public init(standalone: Bool = false) {
        self.standalone = standalone
        var s = Settings()
        s.applyStyleDefaults()
        settings = s
        compose()
        let start = { [weak self] in
            guard let self else { return }
            self.tick = Timer.scheduledTimer(withTimeInterval: 1.0 / 30, repeats: true) { [weak self] _ in
                guard let self else { return }
                let p = self.kernel.playheadBeat
                if abs(p - self.clock.beat) > 0.001 { self.clock.beat = p }
            }
        }
        if Thread.isMainThread { start() } else { DispatchQueue.main.async(execute: start) }
    }

    deinit { tick?.invalidate() }

    // MARK: Composing

    private func compose() {
        var p = Composer.compose(settings)
        for (id, f) in frozen {
            p.notes[id] = Composer.tidy(f.notes, end: p.lengthBeats)
            for i in p.sections.indices where i < f.roles.count { p.sections[i].roles[id] = f.roles[i] }
        }
        piece = p
        recompile()
    }

    /// Sends the current notes to the kernel (after mute / solo / channel / level changes too).
    private func recompile() {
        kernel.load(EventCompiler.compileAll(piece, settings: settings), lengthBeats: piece.lengthBeats)
        revision &+= 1
    }

    /// Change any setting. `recompose: false` for things that don't change the notes (channels, mutes, levels).
    public func update(recompose: Bool = true, _ change: (inout Settings) -> Void) {
        var s = settings
        let oldStyle = s.style
        change(&s)
        if s.style != oldStyle { s.applyStyleDefaults() }
        settings = s
        if recompose { compose() } else { recompile() }
    }

    public func updatePart(_ id: PartID, recompose: Bool = false, _ change: @escaping (inout PartSettings) -> Void) {
        update(recompose: recompose) { $0.edit(id, change) }
    }

    /// Everything new (locked parts stay as they are).
    public func newPiece() {
        update { s in
            s.harmonySeed = RNG.seed(); s.themeSeed = RNG.seed(); s.orchestraSeed = RNG.seed()
            for i in s.parts.indices where !s.parts[i].locked { s.parts[i].seed = RNG.seed() }
        }
    }
    public func newMelody() { update { $0.themeSeed = RNG.seed() } }
    public func newChords() { update { $0.harmonySeed = RNG.seed() } }
    public func newOrchestration() { update { $0.orchestraSeed = RNG.seed() } }

    /// New take on one part's own figures (counter-lines, accompaniment pattern, bass walk…).
    public func reroll(_ id: PartID) {
        if settings.part(id).locked { setLocked(id, false) }
        updatePart(id, recompose: true) { $0.seed = RNG.seed() }
    }

    public func setLocked(_ id: PartID, _ on: Bool) {
        if on {
            frozen[id] = (piece.notes[id] ?? [], piece.sections.map { $0.roles[id] ?? .rest })
        } else {
            frozen[id] = nil
        }
        updatePart(id, recompose: true) { $0.locked = on }
    }

    public func noteTempo(_ t: Double) {
        guard t > 0, abs(t - hostTempo) > 0.01 else { return }
        DispatchQueue.main.async { [weak self] in self?.hostTempo = t }
    }

    /// Roles for one part, section by section (for the lanes).
    public func roles(_ id: PartID) -> [Role] { piece.sections.map { $0.roles[id] ?? .rest } }

    // MARK: State

    public func stateData() -> Data? {
        let f = Dictionary(uniqueKeysWithValues: frozen.map { ($0.key.rawValue, $0.value.notes) })
        let r = Dictionary(uniqueKeysWithValues: frozen.map { ($0.key.rawValue, $0.value.roles) })
        return try? JSONEncoder().encode(Saved(settings: settings, frozen: f, frozenRoles: r))
    }

    public func load(stateData d: Data) {
        guard let saved = try? JSONDecoder().decode(Saved.self, from: d) else { return }
        frozen = [:]
        for (k, notes) in saved.frozen {
            if let id = PartID(rawValue: k) { frozen[id] = (notes, saved.frozenRoles[k] ?? []) }
        }
        settings = saved.settings
        compose()
    }

    // MARK: Export

    public var exportName: String {
        "Overture \(settings.style.title.replacingOccurrences(of: " / ", with: " ")) in \(noteNames[settings.tonic]) \(settings.mode.title)"
    }

    /// Writes the piece as a multi-track MIDI file in the temporary folder.
    public func exportMIDI() -> URL? {
        let tempo = standalone ? settings.tempo : hostTempo
        let data = MIDIFileWriter.data(piece, settings: settings, tempo: tempo)
        let url = FileManager.default.temporaryDirectory.appendingPathComponent(exportName + ".mid")
        do { try data.write(to: url); return url } catch { return nil }
    }
}
