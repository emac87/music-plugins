import SwiftUI
import AVFoundation
import CoreAudioKit
import ReplayKit

/// The Web Tap app is only a carrier for the plugin, plus a tiny test host:
/// it loads the plugin the same way a DAW does and shows how loud the sound arriving from it is.
@main
struct WebTapApp: App {
    var body: some Scene {
        WindowGroup { HostScreen() }
    }
}

func fourCC(_ s: String) -> OSType {
    var result: OSType = 0
    for u in s.utf8.prefix(4) { result = (result << 8) | OSType(u) }
    return result
}

final class MiniHost: ObservableObject {
    @Published var pluginController: UIViewController?
    @Published var status = "Loading the plugin…"
    @Published var level: Float = 0
    @Published var pluginHidden = false

    private let engine = AVAudioEngine()
    private var unit: AVAudioUnit?
    private var peak: Float = 0
    private let lock = NSLock()
    private var timer: Timer?
    private var pullTimer: DispatchSourceTimer?
    private var started = false

    func start() {
        guard !started else { return }
        started = true
        let desc = AudioComponentDescription(componentType: fourCC("aumu"), componentSubType: fourCC("WbTp"),
                                             componentManufacturer: fourCC("EvMc"), componentFlags: 0, componentFlagsMask: 0)
        AVAudioUnit.instantiate(with: desc, options: [.loadOutOfProcess]) { [weak self] unit, error in
            DispatchQueue.main.async { self?.finish(unit, error) }
        }
    }

    private func finish(_ unit: AVAudioUnit?, _ error: Error?) {
        guard let unit = unit else {
            status = "Plugin did not load: " + (error?.localizedDescription ?? "unknown reason")
            return
        }
        self.unit = unit
        engine.attach(unit)
        let autotest = UserDefaults.standard.string(forKey: "autotest") ?? ""
        let peakTap: (AVAudioPCMBuffer) -> Void = { [weak self] buffer in
            guard let self = self, let data = buffer.floatChannelData else { return }
            var p: Float = 0
            let n = Int(buffer.frameLength)
            for ch in 0..<Int(buffer.format.channelCount) {
                let s = data[ch]
                for i in 0..<n { let a = abs(s[i]); if a > p { p = a } }
            }
            self.lock.lock(); if p > self.peak { self.peak = p }; self.lock.unlock()
        }
        if !autotest.isEmpty {
            // Self-test: no speaker involved. The host pulls sound from the plugin at normal speed and measures it.
            guard let format = AVAudioFormat(standardFormatWithSampleRate: 48000, channels: 2) else { return }
            do {
                try engine.enableManualRenderingMode(.offline, format: format, maximumFrameCount: 4096)
                engine.connect(unit, to: engine.mainMixerNode, format: format)
                try engine.start()
            } catch { status = "Audio did not start: \(error.localizedDescription)"; return }
            guard let buffer = AVAudioPCMBuffer(pcmFormat: engine.manualRenderingFormat, frameCapacity: 4096) else { return }
            let pull = DispatchSource.makeTimerSource(queue: DispatchQueue(label: "webtap.selftest", qos: .userInteractive))
            pull.schedule(deadline: .now() + 0.02, repeating: .milliseconds(20), leeway: .milliseconds(2))
            pull.setEventHandler { [weak self] in
                guard let self = self else { return }
                if (try? self.engine.renderOffline(960, to: buffer)) != nil { peakTap(buffer) }
            }
            pull.resume()
            pullTimer = pull
        } else {
            let session = AVAudioSession.sharedInstance()
            try? session.setCategory(.playback, mode: .default, options: [.mixWithOthers])
            try? session.setActive(true)
            let hardware = engine.outputNode.outputFormat(forBus: 0)
            let rate = hardware.sampleRate > 0 ? hardware.sampleRate : 48000
            let format = AVAudioFormat(standardFormatWithSampleRate: rate, channels: 2)
            engine.connect(unit, to: engine.mainMixerNode, format: format)
            engine.mainMixerNode.installTap(onBus: 0, bufferSize: 1024, format: nil) { buffer, _ in peakTap(buffer) }
            do { try engine.start() } catch { status = "Audio did not start: \(error.localizedDescription)"; return }
        }
        status = "Plugin loaded"

        if !autotest.isEmpty {
            let auto = autotest
            var state = unit.auAudioUnit.fullState ?? [:]
            state["webtap.url"] = UserDefaults.standard.string(forKey: "autourl") ?? ("webtap://start?auto=" + auto)
            unit.auAudioUnit.fullState = state
        }
        if UserDefaults.standard.bool(forKey: "autohide") {
            DispatchQueue.main.asyncAfter(deadline: .now() + 9) { [weak self] in
                self?.pluginHidden = true
                // Some DAWs throw the plugin's window away when it closes instead of keeping it; -autorelease copies that.
                if UserDefaults.standard.bool(forKey: "autorelease") { self?.pluginController = nil }
            }
            if UserDefaults.standard.bool(forKey: "autoshow") {
                DispatchQueue.main.asyncAfter(deadline: .now() + 24) { [weak self] in self?.pluginHidden = false }
            }
        }
        unit.auAudioUnit.requestViewController { [weak self] controller in
            DispatchQueue.main.async { self?.pluginController = controller }
        }
        timer = Timer.scheduledTimer(withTimeInterval: 0.25, repeats: true) { [weak self] _ in
            guard let self = self else { return }
            self.lock.lock(); let p = self.peak; self.peak = 0; self.lock.unlock()
            self.level = p
        }
    }
}

/// Apple's own button for starting a broadcast, pointed at Web Tap's broadcast extension.
struct BroadcastButton: UIViewRepresentable {
    func makeUIView(context: Context) -> RPSystemBroadcastPickerView {
        let picker = RPSystemBroadcastPickerView(frame: CGRect(x: 0, y: 0, width: 44, height: 44))
        picker.preferredExtension = "com.evanmcintosh.webtap.broadcast"
        picker.showsMicrophoneButton = false
        return picker
    }
    func updateUIView(_ uiView: RPSystemBroadcastPickerView, context: Context) {}
}

struct PluginView: UIViewControllerRepresentable {
    let controller: UIViewController
    func makeUIViewController(context: Context) -> UIViewController { controller }
    func updateUIViewController(_ uiViewController: UIViewController, context: Context) {}
}

struct HostScreen: View {
    @StateObject private var host = MiniHost()
    var body: some View {
        VStack(spacing: 0) {
            VStack(alignment: .leading, spacing: 4) {
                HStack {
                    Text("WEB TAP  ·  test host").font(.system(size: 13, weight: .heavy)).foregroundColor(Color(red: 0.37, green: 0.83, blue: 1))
                    Spacer()
                    Button(host.pluginHidden ? "Show plugin window" : "Hide plugin window") { host.pluginHidden.toggle() }
                        .font(.system(size: 12, weight: .semibold))
                }
                Text(host.level > 0.0005
                     ? String(format: "Host is hearing the plugin: level %.2f", host.level)
                     : "Host hears silence  ·  " + host.status)
                    .font(.system(size: 13)).foregroundColor(.white)
                GeometryReader { geo in
                    ZStack(alignment: .leading) {
                        Capsule().fill(Color.white.opacity(0.12))
                        Capsule().fill(Color(red: 0.37, green: 0.83, blue: 1))
                            .frame(width: geo.size.width * CGFloat(min(1, host.level)))
                    }
                }.frame(height: 6)
                HStack(spacing: 8) {
                    Text("To use it for real: add Web Tap as an instrument in AUM, Logic or Loopy Pro. For Broadcast mode, start the broadcast here or from Control Center.")
                        .font(.system(size: 11)).foregroundColor(.white.opacity(0.55))
                    Spacer(minLength: 0)
                    BroadcastButton().frame(width: 44, height: 44)
                }
            }
            .padding(.horizontal, 12).padding(.vertical, 8)
            .background(Color(red: 0.03, green: 0.04, blue: 0.06))
            if let controller = host.pluginController, !host.pluginHidden {
                PluginView(controller: controller)
            } else if host.pluginController != nil {
                Spacer()
                Text("Plugin window is hidden.\nThe level bar above shows whether its sound carries on.")
                    .multilineTextAlignment(.center).foregroundColor(.white.opacity(0.7)).padding()
                Spacer()
            } else {
                Spacer()
                Text(host.status).foregroundColor(.white.opacity(0.7))
                Spacer()
            }
        }
        .background(Color(red: 0.047, green: 0.063, blue: 0.086).ignoresSafeArea())
        .onAppear { host.start() }
    }
}
