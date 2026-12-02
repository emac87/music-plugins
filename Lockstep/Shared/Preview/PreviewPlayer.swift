import AVFoundation
import SwiftUI

/// Plays every part inside the container app (no DAW needed) using Apple's built-in sampler.
/// On the Mac it loads the General MIDI sound set; on iOS the sampler's default tone is used.
public final class PreviewPlayer: ObservableObject {
    @Published public var playing = false
    @Published public var tempo: Double = 90

    private let engine: LockstepEngine
    private let audio = AVAudioEngine()
    private let drums = AVAudioUnitSampler()
    private let lead = AVAudioUnitSampler()
    private let bassSampler = AVAudioUnitSampler()
    private var timer: DispatchSourceTimer?
    private let queue = DispatchQueue(label: "lockstep.preview", qos: .userInteractive)
    private var beat = 0.0
    private var last = DispatchTime.now()
    private var started = false

    public init(engine: LockstepEngine) {
        self.engine = engine
        tempo = Double(engine.settings.style.profile.tempoHint)
        engine.onAudition = { [weak self] st, d1, d2 in
            guard let self else { return }
            self.startAudio()
            self.send(st, d1, d2)
        }
    }

    private func startAudio() {
        guard !started else { return }
        #if os(iOS)
        try? AVAudioSession.sharedInstance().setCategory(.playback, options: [.mixWithOthers])
        try? AVAudioSession.sharedInstance().setActive(true)
        #endif
        audio.attach(drums); audio.attach(lead); audio.attach(bassSampler)
        audio.connect(bassSampler, to: audio.mainMixerNode, format: nil)
        audio.connect(drums, to: audio.mainMixerNode, format: nil)
        audio.connect(lead, to: audio.mainMixerNode, format: nil)
        #if os(macOS)
        let dls = URL(fileURLWithPath: "/System/Library/Components/CoreAudio.component/Contents/Resources/gs_instruments.dls")
        try? drums.loadSoundBankInstrument(at: dls, program: 0, bankMSB: UInt8(kAUSampler_DefaultPercussionBankMSB), bankLSB: 0)
        try? lead.loadSoundBankInstrument(at: dls, program: 81, bankMSB: UInt8(kAUSampler_DefaultMelodicBankMSB), bankLSB: 0)
        try? bassSampler.loadSoundBankInstrument(at: dls, program: 38, bankMSB: UInt8(kAUSampler_DefaultMelodicBankMSB), bankLSB: 0)
        #endif
        try? audio.start()
        started = true
    }

    public func toggle() { playing ? stop() : play() }

    public func play() {
        startAudio()
        engine.noteTempo(tempo)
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
            engine.kernel.process(beat: 0, tempo: tempo, sampleRate: 1000, frames: 1, playing: false) { [self] _, st, d1, d2, _ in self.send(st, d1, d2) }
        }
    }

    private func step() {
        let now = DispatchTime.now()
        let ms = Double(now.uptimeNanoseconds - last.uptimeNanoseconds) / 1_000_000
        last = now
        let frames = max(1, Int(ms.rounded()))
        let t = tempo
        engine.kernel.process(beat: beat, tempo: t, sampleRate: 1000, frames: frames, playing: true) { [self] _, st, d1, d2, _ in
            self.send(st, d1, d2)
        }
        beat += Double(frames) / 1000 * t / 60
    }

    private func send(_ st: UInt8, _ d1: UInt8, _ d2: UInt8) {
        let ch = Int(st & 0x0F)
        // Pick the preview sound by the kind of part on this channel.
        let kind = engine.settings.parts.first(where: { $0.channel - 1 == ch })?.kind ?? .melody
        let target: AVAudioUnitSampler, outCh: UInt8
        switch kind {
        case .drums: target = drums; outCh = 9
        case .bass: target = bassSampler; outCh = 1
        case .melody: target = lead; outCh = 0
        }
        if st & 0xF0 == 0x90 { target.startNote(d1, withVelocity: d2, onChannel: outCh) }
        else { target.stopNote(d1, onChannel: outCh) }
    }
}

/// Play / Stop + tempo, shown in the container app's header.
public struct PreviewTransport: View {
    @ObservedObject var player: PreviewPlayer
    public init(player: PreviewPlayer) { self.player = player }
    public var body: some View {
        HStack(spacing: 8) {
            Button { player.toggle() } label: {
                Image(systemName: player.playing ? "stop.fill" : "play.fill").frame(width: 18)
            }
            .buttonStyle(Pill(color: Theme.drums, filled: player.playing))
            Stepper(value: $player.tempo, in: 60...180, step: 1) {
                Text("\(Int(player.tempo)) BPM").font(.system(size: 12, weight: .semibold, design: .rounded))
            }
            .fixedSize()
        }
    }
}
