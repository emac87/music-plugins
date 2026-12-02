import AudioToolbox
import AVFoundation
import CoreAudioKit

/// AUv3 MIDI processor ('aumi'). An instance plays every part (each on its own channel, and on its
/// own MIDI output for hosts like AUM / Loopy Pro) or one part of a linked set, locked to the host's
/// beat position, and passes incoming MIDI straight through.
public final class LockstepAudioUnit: AUAudioUnit {
    public let engine: LockstepEngine

    private var outputBus: AUAudioUnitBus!
    private var _outputBusses: AUAudioUnitBusArray!
    private var _inputBusses: AUAudioUnitBusArray!

    private var midiOut: AUMIDIOutputEventBlock?
    private var musicalContext: AUHostMusicalContextBlock?
    private var transportState: AUHostTransportStateBlock?
    private let scratch = UnsafeMutablePointer<UInt8>.allocate(capacity: 4)
    private var silence: UnsafeMutablePointer<Float>?
    private var silenceFrames: AUAudioFrameCount = 0
    private var sampleRate: Double = 44_100
    private static let stateKey = "lockstep"

    public override init(componentDescription: AudioComponentDescription,
                         options: AudioComponentInstantiationOptions = []) throws {
        engine = LockstepEngine()
        try super.init(componentDescription: componentDescription, options: options)
        // Hosts drive MIDI FX through an audio render call, so expose one silent output bus.
        let format = AVAudioFormat(standardFormatWithSampleRate: 44_100, channels: 2)!
        outputBus = try AUAudioUnitBus(format: format)
        outputBus.maximumChannelCount = 2
        _outputBusses = AUAudioUnitBusArray(audioUnit: self, busType: .output, busses: [outputBus])
        _inputBusses = AUAudioUnitBusArray(audioUnit: self, busType: .input, busses: [])
        parameterTree = AUParameterTree.createTree(withChildren: [])
        maximumFramesToRender = 4096
        engine.onPartsChanged = { [weak self] in
            guard let self else { return }
            self.willChangeValue(forKey: "midiOutputNames")
            self.didChangeValue(forKey: "midiOutputNames")
        }
    }

    deinit {
        scratch.deallocate()
        silence?.deallocate()
    }

    public override var outputBusses: AUAudioUnitBusArray { _outputBusses }
    public override var inputBusses: AUAudioUnitBusArray { _inputBusses }
    /// Output 1 carries every part; outputs 2… carry one part each (fixed count, names follow the parts).
    public override var midiOutputNames: [String] {
        let s = engine.settings
        return ["All parts"] + (0..<Settings.maxParts).map { i in
            i < s.parts.count ? "\(i + 1) \(s.name(of: s.parts[i].id))" : "\(i + 1) (empty)"
        }
    }
    public override var supportsUserPresets: Bool { false }
    public override var canProcessInPlace: Bool { true }

    // MARK: State saved in the host project

    public override var fullState: [String: Any]? {
        get {
            var s = super.fullState ?? [:]
            if let d = engine.stateData() { s[Self.stateKey] = d }
            return s
        }
        set {
            super.fullState = newValue
            guard let d = newValue?[Self.stateKey] as? Data else { return }
            if Thread.isMainThread { engine.load(stateData: d) }
            else { DispatchQueue.main.async { [engine] in engine.load(stateData: d) } }
        }
    }

    // MARK: Render

    public override func allocateRenderResources() throws {
        try super.allocateRenderResources()
        midiOut = midiOutputEventBlock
        musicalContext = musicalContextBlock
        transportState = transportStateBlock
        sampleRate = outputBus.format.sampleRate
        let frames = maximumFramesToRender
        if silence == nil || silenceFrames < frames {
            silence?.deallocate()
            silence = .allocate(capacity: Int(frames) * 2)
            silence!.initialize(repeating: 0, count: Int(frames) * 2)
            silenceFrames = frames
        }
    }

    public override func deallocateRenderResources() {
        midiOut = nil
        musicalContext = nil
        transportState = nil
        super.deallocateRenderResources()
    }

    public override var internalRenderBlock: AUInternalRenderBlock {
        let kernel = engine.kernel
        let engine = self.engine
        let scratch = self.scratch
        return { [unowned self] _, timestamp, frameCount, _, outputData, eventList, _ in
            var tempo = 120.0, beat = 0.0
            var haveBeat = false
            if let mc = self.musicalContext {
                var num = 0.0, down = 0.0
                var den = 0, offset = 0
                if mc(&tempo, &num, &den, &beat, &offset, &down) { haveBeat = true }
            }
            var playing = false
            if let ts = self.transportState {
                var flags = AUHostTransportStateFlags()
                var st = 0.0, cs = 0.0, ce = 0.0
                if ts(&flags, &st, &cs, &ce) { playing = flags.contains(.moving) }
            }
            engine.noteTempo(tempo)

            // Silent audio out.
            let abl = UnsafeMutableAudioBufferListPointer(outputData)
            for i in 0..<abl.count {
                let bytes = Int(frameCount) * MemoryLayout<Float>.size
                if let p = abl[i].mData { memset(p, 0, bytes) }
                else if let s = self.silence { abl[i].mData = UnsafeMutableRawPointer(s + i % 2 * Int(self.silenceFrames)) }
                abl[i].mDataByteSize = UInt32(bytes)
            }

            guard let out = self.midiOut else { return noErr }
            let start = AUEventSampleTime(timestamp.pointee.mSampleTime)

            // MIDI thru (your keyboard still reaches the instrument).
            var ev = eventList
            while let e = ev {
                if e.pointee.head.eventType == .MIDI {
                    var midi = e.pointee.MIDI
                    let len = Int(min(midi.length, 3))
                    withUnsafeBytes(of: &midi.data) { raw in
                        for k in 0..<len { scratch[k] = raw[k] }
                    }
                    _ = out(midi.eventSampleTime, midi.cable, len, scratch)
                }
                ev = UnsafePointer(e.pointee.head.next)
            }

            kernel.process(beat: beat, tempo: tempo, sampleRate: self.sampleRate,
                           frames: Int(frameCount), playing: playing && haveBeat) { off, st, d1, d2, port in
                scratch[0] = st; scratch[1] = d1; scratch[2] = d2
                let t = start + AUEventSampleTime(off)
                _ = out(t, 0, 3, scratch)
                if port > 0 && Int(port) <= Settings.maxParts { _ = out(t, port, 3, scratch) }
            }
            return noErr
        }
    }
}
