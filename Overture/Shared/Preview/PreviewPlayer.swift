import AVFoundation
import CoreMIDI
import SwiftUI

/// Plays the piece inside the app (no DAW needed): each part through its own General MIDI sound
/// (bundled TimGM6mb sound set), and/or out of a virtual MIDI port called "Overture" for other apps.
public final class PreviewPlayer: ObservableObject {
    @Published public private(set) var playing = false
    @Published public var sounds = true
    @Published public var midiOut = false {
        didSet { if midiOut { port.open() } }
    }

    private let engine: OvertureEngine
    private let audio = AVAudioEngine()
    private var samplers: [PartID: AVAudioUnitSampler] = [:]
    private var timer: DispatchSourceTimer?
    private let queue = DispatchQueue(label: "overture.preview", qos: .userInteractive)
    private var beat = 0.0
    private var last = DispatchTime.now()
    private var started = false
    private let port = VirtualMIDISource(name: "Overture")
    /// MIDI channel → the part whose sound plays it.
    private var channelMap = [PartID?](repeating: nil, count: 16)

    public init(engine: OvertureEngine) {
        self.engine = engine
    }

    private func startAudio() {
        guard !started else { return }
        #if os(iOS)
        try? AVAudioSession.sharedInstance().setCategory(.playback, options: [.mixWithOthers])
        try? AVAudioSession.sharedInstance().setActive(true)
        #endif
        let bank = Bundle.main.url(forResource: "TimGM6mb", withExtension: "sf2")
        for id in PartID.allCases {
            let s = AVAudioUnitSampler()
            audio.attach(s)
            audio.connect(s, to: audio.mainMixerNode, format: nil)
            if let bank {
                try? s.loadSoundBankInstrument(at: bank, program: id.gmProgram,
                                               bankMSB: UInt8(kAUSampler_DefaultMelodicBankMSB), bankLSB: 0)
            }
            s.volume = id.isBass ? 0.85 : 0.75
            samplers[id] = s
        }
        audio.mainMixerNode.outputVolume = 0.9
        try? audio.start()
        started = true
    }

    private func rebuildChannelMap() {
        var m = [PartID?](repeating: nil, count: 16)
        for p in engine.settings.parts.reversed() { m[max(0, min(15, p.channel - 1))] = p.id }
        channelMap = m
    }

    public func toggle() { playing ? stop() : play() }

    public func play() {
        startAudio()
        rebuildChannelMap()
        if midiOut { port.open() }
        beat = 0
        last = .now()
        playing = true
        let t = DispatchSource.makeTimerSource(queue: queue)
        t.schedule(deadline: .now(), repeating: .milliseconds(4), leeway: .milliseconds(1))
        t.setEventHandler { [weak self] in self?.step() }
        t.resume()
        timer = t
    }

    public func stop() {
        timer?.cancel(); timer = nil
        playing = false
        queue.async { [self] in
            engine.kernel.process(beat: 0, tempo: 120, sampleRate: 1000, frames: 1, playing: false) { [self] _, st, d1, d2, _ in
                self.send(st, d1, d2)
            }
            for s in samplers.values { for ch in 0..<16 { s.sendController(123, withValue: 0, onChannel: UInt8(ch)) } }
        }
    }

    /// Call after channel changes so the right sound plays each channel.
    public func partsChanged() { queue.async { [weak self] in self?.rebuildChannelMap() } }

    private func step() {
        let now = DispatchTime.now()
        let ms = Double(now.uptimeNanoseconds - last.uptimeNanoseconds) / 1_000_000
        last = now
        let frames = max(1, Int(ms.rounded()))
        let t = max(20, engine.settings.tempo)
        engine.kernel.process(beat: beat, tempo: t, sampleRate: 1000, frames: frames, playing: true) { [self] _, st, d1, d2, _ in
            self.send(st, d1, d2)
        }
        beat += Double(frames) / 1000 * t / 60
    }

    private func send(_ st: UInt8, _ d1: UInt8, _ d2: UInt8) {
        if midiOut { port.send(st, d1, d2) }
        guard sounds else { return }
        let ch = Int(st & 0x0F)
        guard let id = channelMap[ch], let s = samplers[id] else { return }
        if st & 0xF0 == 0x90 && d2 > 0 { s.startNote(d1, withVelocity: d2, onChannel: 0) }
        else { s.stopNote(d1, onChannel: 0) }
    }
}

/// A virtual MIDI source other apps (Logic, AUM, synths) can listen to.
final class VirtualMIDISource {
    private var client = MIDIClientRef()
    private var source = MIDIEndpointRef()
    private let name: String
    private var isOpen = false
    private var buffer = [UInt8](repeating: 0, count: 256)

    init(name: String) { self.name = name }

    func open() {
        guard !isOpen else { return }
        guard MIDIClientCreate(name as CFString, nil, nil, &client) == noErr else { return }
        guard MIDISourceCreate(client, name as CFString, &source) == noErr else { return }
        isOpen = true
    }

    func send(_ st: UInt8, _ d1: UInt8, _ d2: UInt8) {
        guard isOpen else { return }
        buffer.withUnsafeMutableBytes { raw in
            let list = raw.baseAddress!.assumingMemoryBound(to: MIDIPacketList.self)
            var pkt = MIDIPacketListInit(list)
            let bytes: [UInt8] = [st, d1, d2]
            pkt = MIDIPacketListAdd(list, raw.count, pkt, 0, 3, bytes)
            MIDIReceived(source, list)
        }
    }
}

/// Play / Stop, tempo and output switches for the standalone app.
public struct PreviewTransport: View {
    @ObservedObject var player: PreviewPlayer
    @ObservedObject var engine: OvertureEngine
    public init(player: PreviewPlayer, engine: OvertureEngine) { self.player = player; self.engine = engine }
    public var body: some View {
        HStack(spacing: 8) {
            Button { player.toggle() } label: {
                Image(systemName: player.playing ? "stop.fill" : "play.fill").frame(width: 18)
            }
            .buttonStyle(Pill(color: Theme.gold, filled: player.playing))
            Stepper(value: Binding(get: { engine.settings.tempo }, set: { v in engine.update(recompose: false) { $0.tempo = v } }),
                    in: 40...200, step: 2) {
                Text("\(Int(engine.settings.tempo)) BPM").font(.system(size: 12, weight: .semibold, design: .rounded)).monospacedDigit()
            }
            .fixedSize()
            Menu {
                Toggle("Built-in sounds", isOn: $player.sounds)
                Toggle("Send MIDI out (\"Overture\" port)", isOn: $player.midiOut)
            } label: {
                Image(systemName: player.midiOut ? "cable.connector" : "speaker.wave.2.fill")
            }
            .menuStyle(.borderlessButton)
            .fixedSize()
        }
    }
}
