import AudioToolbox
import AVFoundation

/// The plugin the DAW loads: an instrument with no keys. Its sound is whatever the page is playing.
public final class WebTapAudioUnit: AUAudioUnit {
    static let maxFrames = 16384
    let core = WebTapCore()

    private var outputBus: AUAudioUnitBus!
    private var outputArray: AUAudioUnitBusArray!
    private let bufL = UnsafeMutablePointer<Float>.allocate(capacity: WebTapAudioUnit.maxFrames)
    private let bufR = UnsafeMutablePointer<Float>.allocate(capacity: WebTapAudioUnit.maxFrames)

    public override init(componentDescription: AudioComponentDescription, options: AudioComponentInstantiationOptions = []) throws {
        bufL.initialize(repeating: 0, count: WebTapAudioUnit.maxFrames)
        bufR.initialize(repeating: 0, count: WebTapAudioUnit.maxFrames)
        try super.init(componentDescription: componentDescription, options: options)
        let format = AVAudioFormat(standardFormatWithSampleRate: 48000, channels: 2)!
        outputBus = try AUAudioUnitBus(format: format)
        outputArray = AUAudioUnitBusArray(audioUnit: self, busType: .output, busses: [outputBus])
        maximumFramesToRender = 4096
        core.setHostSampleRate(48000)
        // Start the browser straight away so sound can flow even before the plugin window is opened.
        let core = self.core
        DispatchQueue.main.async {
            core.ensureWebView()
            if core.webView?.window == nil { core.park() }
        }
    }

    deinit {
        bufL.deallocate()
        bufR.deallocate()
    }

    public override var outputBusses: AUAudioUnitBusArray { outputArray }
    public override var channelCapabilities: [NSNumber]? { [0, 2] }

    public override func allocateRenderResources() throws {
        try super.allocateRenderResources()
        let rate = outputBus.format.sampleRate
        let core = self.core
        DispatchQueue.main.async { core.setHostSampleRate(rate) }
    }

    public override var internalRenderBlock: AUInternalRenderBlock {
        let ring = core.ring
        let pipe = core.broadcastPipe
        let source = core.sourceFlag, rate = core.rateFlag
        let left = bufL, right = bufR
        let cap = AUAudioFrameCount(WebTapAudioUnit.maxFrames)
        return { _, _, frameCount, _, outputData, _, _ in
            let frames = frameCount < cap ? frameCount : cap
            if tapflag_get(source) == 1 {
                sharedtap_read(pipe, left, right, Int32(frames), Double(tapflag_get(rate)))
            } else {
                tapring_read(ring, left, right, Int32(frames))
            }
            let abl = UnsafeMutableAudioBufferListPointer(outputData)
            let bytes = Int(frames) * MemoryLayout<Float>.size
            var ch = 0
            while ch < abl.count {
                let src = ch == 0 ? left : right
                if let dst = abl[ch].mData {
                    memcpy(dst, src, bytes)
                } else {
                    abl[ch].mData = UnsafeMutableRawPointer(src)
                }
                abl[ch].mDataByteSize = UInt32(bytes)
                ch += 1
            }
            return noErr
        }
    }

    /// Saved with the DAW project: the page that was open.
    public override var fullState: [String: Any]? {
        get {
            var state = super.fullState ?? [:]
            state["webtap.url"] = core.savedAddress
            state["webtap.broadcast"] = core.broadcastMode
            return state
        }
        set {
            super.fullState = newValue
            let address = newValue?["webtap.url"] as? String
            let broadcast = newValue?["webtap.broadcast"] as? Bool
            if address != nil || broadcast != nil {
                let core = self.core
                DispatchQueue.main.async {
                    if let broadcast = broadcast { core.setBroadcastMode(broadcast) }
                    if let address = address { core.load(address) }
                }
            }
        }
    }
}
