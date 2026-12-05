import Foundation
import WebKit
import QuartzCore
import UIKit

/// The heart of Web Tap: owns the hidden-or-visible web browser and the pipe that carries
/// the page's sound to the audio thread. One per plugin instance.
final class WebTapCore: NSObject, WKScriptMessageHandler, WKNavigationDelegate, WKUIDelegate {
    static let startAddress = "webtap://start"

    /// The pipe: page sound goes in on the main thread, the audio thread reads it out.
    let ring: OpaquePointer = tapring_create(1 << 17)

    /// The broadcast pipe (everything the phone plays, when a Web Tap broadcast is running). Nil if unavailable.
    let broadcastPipe: OpaquePointer? = WebTapShared.openBroadcastPipe()
    /// Which source the audio thread plays: 0 = the page, 1 = the broadcast.
    let sourceFlag: OpaquePointer = tapflag_create(0)
    /// The DAW's sample rate, for the audio thread.
    let rateFlag: OpaquePointer = tapflag_create(48000)
    private(set) var broadcastMode = false
    private var lastBroadcastPos: UInt32 = 0
    private var lastBroadcastChange: CFTimeInterval = 0

    /// Ad blocker on or off (remembered on this device).
    private(set) var adBlockOn: Bool = (UserDefaults.standard.object(forKey: "webtap.adblock") as? Bool) ?? true
    private var adRules: WKContentRuleList?
    private var adRulesRequested = false

    /// Where the browser lives while the plugin window is closed, so iOS keeps treating the page as on screen.
    private var keeperWindow: UIWindow?
    var lastScene: UIWindowScene?

    private(set) var webView: WKWebView?
    private(set) var hostSampleRate: Double = 48000
    private var pendingAddress: String? = WebTapCore.startAddress

    // What the screen shows
    private(set) var lastAudioTime: CFTimeInterval = 0
    private(set) var sourceRate: Double = 0
    private(set) var lastLog = ""
    /// What happened while the plugin window was last closed (from the page), for the status line.
    private(set) var closedReport = ""
    private(set) var closedReportTime: CFTimeInterval = 0
    private var parkedScene = "none"
    private(set) var parkCount = 0
    private var sceneObservers: [NSObjectProtocol] = []
    private var sceneInBackground = false
    private var blocksWhileClosed = 0
    var onForeground: (() -> Void)?
    var sceneLog = ""
    /// Address to save in the DAW project (written on the main thread, read anywhere).
    private(set) var savedAddress = WebTapCore.startAddress
    var onChange: (() -> Void)?

    // Which sound source in the page is being listened to
    private var activeSource = ""
    private var activeSourceTime: CFTimeInterval = 0

    // Sample-rate conversion memory
    private var resamplePos: Double = 0
    private var prevL: Float = 0, prevR: Float = 0
    private var scratch = [Float](repeating: 0, count: 16384)

    deinit {
        tapring_destroy(ring)
        if let pipe = broadcastPipe { sharedtap_close(pipe) }
        tapflag_destroy(sourceFlag)
        tapflag_destroy(rateFlag)
    }

    func setHostSampleRate(_ rate: Double) {
        hostSampleRate = rate > 8000 ? rate : 48000
        tapflag_set(rateFlag, Int32(hostSampleRate))
        // Gather about 90 ms before playing; never sit more than about 400 ms behind.
        tapring_set_levels(ring, Int32(hostSampleRate * 0.09), Int32(hostSampleRate * 0.4))
    }

    var isFlowing: Bool { CACurrentMediaTime() - lastAudioTime < 0.6 }

    /// True while a broadcast is delivering sound (checked from the screen's timer).
    var isBroadcastRunning: Bool {
        guard let pipe = broadcastPipe else { return false }
        let pos = sharedtap_write_pos(pipe)
        let now = CACurrentMediaTime()
        if pos != lastBroadcastPos { lastBroadcastPos = pos; lastBroadcastChange = now }
        return lastBroadcastChange > 0 && now - lastBroadcastChange < 1.0
    }

    /// Switches between taking sound from the page and taking it from a broadcast. Main thread only.
    func setBroadcastMode(_ on: Bool) {
        guard on != broadcastMode else { return }
        broadcastMode = on
        tapflag_set(sourceFlag, on ? 1 : 0)
        lastLog = ""
        installScript()
        // The page has to start again so its sound goes the new way.
        if let wv = webView {
            if wv.url?.host == "webtap.invalid" || wv.url == nil { load(WebTapCore.startAddress) } else { wv.reload() }
        }
        onChange?()
    }

    // MARK: Staying alive with the window closed

    /// Moves the browser into the plugin's own off-screen window. Call when the plugin window goes away.
    func park() {
        guard let wv = webView, wv.window == nil || wv.window !== keeperWindow else { return }
        if keeperWindow == nil {
            let frame = CGRect(x: 0, y: 0, width: 390, height: 700)
            let window: UIWindow
            if let scene = lastScene { window = UIWindow(windowScene: scene); window.frame = frame } else { window = UIWindow(frame: frame) }
            window.windowLevel = UIWindow.Level(rawValue: UIWindow.Level.normal.rawValue - 1)
            window.isUserInteractionEnabled = false
            window.rootViewController = UIViewController()
            keeperWindow = window
        }
        guard let keeper = keeperWindow, let host = keeper.rootViewController?.view else { return }
        keeper.isHidden = false
        // Added straight into the keeper window (no separate removal), so the page is never without a window.
        wv.translatesAutoresizingMaskIntoConstraints = true
        wv.frame = host.bounds
        wv.autoresizingMask = [.flexibleWidth, .flexibleHeight]
        host.addSubview(wv)
        if let scene = keeper.windowScene {
            switch scene.activationState {
            case .foregroundActive: parkedScene = "active"
            case .foregroundInactive: parkedScene = "inactive"
            case .background: parkedScene = "background"
            default: parkedScene = "unattached"
            }
        } else { parkedScene = "none" }
        parkCount += 1
        noteMoved(closed: true)
    }

    /// Tells the page its window just changed, so a player iOS paused during the move starts again.
    func noteMoved(closed: Bool) {
        let js = "window.__webtapWindowMoved && window.__webtapWindowMoved(\(closed ? "true" : "false"))"
        webView?.evaluateJavaScript(js, completionHandler: nil)
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.4) { [weak self] in
            self?.webView?.evaluateJavaScript(js, completionHandler: nil)
        }
    }

    /// Most DAWs do not take the plugin's view out of its window when the window closes; iOS just puts the window's
    /// scene in the background. So the scene is watched too, and the page is told the same way.
    func watchScenes() {
        guard sceneObservers.isEmpty else { return }
        let center = NotificationCenter.default
        sceneObservers.append(center.addObserver(forName: UIScene.didEnterBackgroundNotification, object: nil, queue: .main) { [weak self] _ in
            guard let self = self else { return }
            self.sceneLog = String((self.sceneLog + " bg").suffix(24))
            self.sceneInBackground = true
            self.blocksWhileClosed = 0
            self.noteMoved(closed: true)
            // The plugin window's scene is now in the background, and the browser counts as in the background with it.
            // A moment later (once iOS has finished saying so) the browser is moved into the plugin's own off-screen
            // window, which does not belong to the closed window, so the page is treated as on screen again.
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.35) { [weak self] in
                guard let self = self, self.sceneInBackground else { return }
                self.park()
            }
        })
        sceneObservers.append(center.addObserver(forName: UIScene.willEnterForegroundNotification, object: nil, queue: .main) { [weak self] _ in
            guard let self = self else { return }
            self.sceneLog = String((self.sceneLog + " fg").suffix(24))
            self.sceneInBackground = false
            self.onForeground?()
            if self.closedReport.isEmpty || CACurrentMediaTime() - self.closedReportTime > 5 {
                self.closedReport = "While closed: no report from the page yet (" + self.sceneLog.trimmingCharacters(in: .whitespaces) + ")"
                self.closedReportTime = CACurrentMediaTime()
            }
            self.noteMoved(closed: false)
        })
    }

    /// Call after the browser has been put back into the plugin window.
    func unpark() { keeperWindow?.isHidden = true; noteMoved(closed: false) }

    // MARK: Ad blocker

    func setAdBlock(_ on: Bool) {
        guard on != adBlockOn else { return }
        adBlockOn = on
        UserDefaults.standard.set(on, forKey: "webtap.adblock")
        installScript()
        applyAdBlock()
        if let wv = webView, wv.url != nil, wv.url?.host != "webtap.invalid" { wv.reload() }
        onChange?()
    }

    private func applyAdBlock() {
        guard let content = webView?.configuration.userContentController else { return }
        content.removeAllContentRuleLists()
        if adBlockOn, let rules = adRules { content.add(rules) }
    }

    private func prepareAdBlock() {
        guard !adRulesRequested else { applyAdBlock(); return }
        adRulesRequested = true
        guard let store = WKContentRuleListStore.default() else { return }
        let id = AdRules.identifier
        store.lookUpContentRuleList(forIdentifier: id) { [weak self] list, _ in
            if let list = list {
                DispatchQueue.main.async { self?.adRules = list; self?.applyAdBlock() }
                return
            }
            store.compileContentRuleList(forIdentifier: id, encodedContentRuleList: AdRules.json()) { list, error in
                DispatchQueue.main.async {
                    if let list = list { self?.adRules = list; self?.applyAdBlock() }
                    else { self?.lastLog = "Ad blocker could not start: " + (error?.localizedDescription ?? "unknown reason") }
                }
            }
        }
    }

    private func installScript() {
        guard let content = webView?.configuration.userContentController else { return }
        content.removeAllUserScripts()
        let bundle = Bundle(for: WebTapCore.self)
        var js = "window.__webtapSR=\(Int(hostSampleRate));window.__webtapMode='\(broadcastMode ? "broadcast" : "page")';window.__webtapAds=\(adBlockOn ? "true" : "false");\n"
        if let url = bundle.url(forResource: "tap", withExtension: "js"), let text = try? String(contentsOf: url, encoding: .utf8) {
            js += text
        } else {
            lastLog = "tap.js missing from the plugin"
        }
        content.addUserScript(WKUserScript(source: js, injectionTime: .atDocumentStart, forMainFrameOnly: false))
    }
    var bufferedMilliseconds: Int { Int(Double(tapring_available(ring)) / hostSampleRate * 1000) }

    // MARK: Browser

    /// Makes the browser if it does not exist yet. Main thread only.
    @discardableResult
    func ensureWebView() -> WKWebView {
        if let wv = webView { return wv }
        watchScenes()
        let cfg = WKWebViewConfiguration()
        #if os(iOS)
        cfg.allowsInlineMediaPlayback = true
        #endif
        cfg.mediaTypesRequiringUserActionForPlayback = []
        // Keep the page running at full speed when it is not on screen.
        if #available(iOS 17.0, *) { cfg.preferences.inactiveSchedulingPolicy = .none }
        cfg.applicationNameForUserAgent = "Version/18.0 Mobile/15E148 Safari/604.1"
        let content = WKUserContentController()
        content.add(WeakMessageHandler(self), name: "tap")
        cfg.userContentController = content
        let wv = WKWebView(frame: CGRect(x: 0, y: 0, width: 400, height: 600), configuration: cfg)
        wv.navigationDelegate = self
        wv.uiDelegate = self
        wv.allowsBackForwardNavigationGestures = true
        #if os(iOS)
        wv.isOpaque = false
        wv.backgroundColor = UIColor(red: 0.047, green: 0.063, blue: 0.086, alpha: 1)
        #endif
        webView = wv
        installScript()
        prepareAdBlock()
        if let address = pendingAddress {
            pendingAddress = nil
            load(address)
        }
        return wv
    }

    /// Opens an address, a search, or the built-in start page. Main thread only.
    func load(_ text: String) {
        let trimmed = text.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty else { return }
        guard let wv = webView else { pendingAddress = trimmed; return }
        if trimmed.hasPrefix("webtap://start") {
            var auto = ""
            if let comps = URLComponents(string: trimmed), let v = comps.queryItems?.first(where: { $0.name == "auto" })?.value { auto = v }
            let bundle = Bundle(for: WebTapCore.self)
            var html = "<h1>Web Tap</h1>"
            if let url = bundle.url(forResource: "start", withExtension: "html"), let t = try? String(contentsOf: url, encoding: .utf8) { html = t }
            html = html.replacingOccurrences(of: "__AUTO__", with: auto)
            savedAddress = WebTapCore.startAddress
            wv.loadHTMLString(html, baseURL: URL(string: "https://webtap.invalid/"))
            return
        }
        var address = trimmed
        let looksLikeAddress = !address.contains(" ") && address.contains(".")
        if !looksLikeAddress && !address.contains("://") {
            let q = address.addingPercentEncoding(withAllowedCharacters: .urlQueryAllowed) ?? address
            address = "https://duckduckgo.com/?q=" + q
        } else if !address.contains("://") {
            address = "https://" + address
        }
        guard let url = URL(string: address) else { return }
        wv.load(URLRequest(url: url))
    }

    var displayAddress: String {
        guard let url = webView?.url else { return "" }
        if url.host == "webtap.invalid" { return "" }
        return url.absoluteString
    }

    func webView(_ webView: WKWebView, didCommit navigation: WKNavigation!) { noteAddress() }
    func webView(_ webView: WKWebView, didFinish navigation: WKNavigation!) { noteAddress() }
    func webView(_ webView: WKWebView, didFail navigation: WKNavigation!, withError error: Error) { onChange?() }
    func webView(_ webView: WKWebView, didFailProvisionalNavigation navigation: WKNavigation!, withError error: Error) {
        lastLog = "Could not open page: " + error.localizedDescription
        onChange?()
    }
    private func noteAddress() {
        if let url = webView?.url, url.host != "webtap.invalid" { savedAddress = url.absoluteString }
        onChange?()
    }

    /// Links that want a new tab or window open in this same browser.
    func webView(_ webView: WKWebView, createWebViewWith configuration: WKWebViewConfiguration,
                 for navigationAction: WKNavigationAction, windowFeatures: WKWindowFeatures) -> WKWebView? {
        if navigationAction.targetFrame == nil { webView.load(navigationAction.request) }
        return nil
    }

    // MARK: Sound arriving from the page

    func userContentController(_ userContentController: WKUserContentController, didReceive message: WKScriptMessage) {
        guard let dict = message.body as? [String: Any], let kind = dict["t"] as? String else { return }
        if kind == "rep" {
            closedReport = ((dict["m"] as? String) ?? "") + ", plugin got \(blocksWhileClosed) blocks, parked \(parkCount) (" + sceneLog.trimmingCharacters(in: .whitespaces) + ")"
            closedReportTime = CACurrentMediaTime()
            return
        }
        if kind == "log" {
            lastLog = (dict["m"] as? String) ?? ""
            return
        }
        guard kind == "pcm", let id = dict["id"] as? String, let b64 = dict["d"] as? String,
              let data = Data(base64Encoded: b64), data.count >= 8 else { return }
        if sceneInBackground { blocksWhileClosed += 1 }
        let now = CACurrentMediaTime()
        if id != activeSource {
            // Only one source at a time for now: switch when the current one has gone quiet.
            if now - activeSourceTime < 0.3 { return }
            activeSource = id
            resamplePos = 0; prevL = 0; prevR = 0
        }
        activeSourceTime = now
        lastAudioTime = now
        let rate = (dict["sr"] as? NSNumber)?.doubleValue ?? hostSampleRate
        sourceRate = rate
        push(data, rate: rate)
    }

    private func push(_ data: Data, rate: Double) {
        data.withUnsafeBytes { (raw: UnsafeRawBufferPointer) in
            let frames = raw.count / 8
            guard frames > 0, let base = raw.baseAddress else { return }
            let src = base.assumingMemoryBound(to: Float.self)
            if abs(rate - hostSampleRate) < 1 {
                tapring_write(ring, src, Int32(frames))
                return
            }
            // Different sample rate: stretch or squeeze to the DAW's rate (straight-line blend).
            let step = rate / hostSampleRate
            let needed = Int(Double(frames) / step) + 8
            if scratch.count < needed * 2 { scratch = [Float](repeating: 0, count: needed * 2) }
            var p = resamplePos
            var outFrames = 0
            let last = Double(frames - 1)
            scratch.withUnsafeMutableBufferPointer { out in
                while p < last && outFrames < needed {
                    let fl = p.rounded(.down)
                    let i = Int(fl)
                    let frac = Float(p - fl)
                    let aL = i < 0 ? prevL : src[i * 2]
                    let aR = i < 0 ? prevR : src[i * 2 + 1]
                    let bL = src[(i + 1) * 2]
                    let bR = src[(i + 1) * 2 + 1]
                    out[outFrames * 2] = aL + (bL - aL) * frac
                    out[outFrames * 2 + 1] = aR + (bR - aR) * frac
                    outFrames += 1
                    p += step
                }
                tapring_write(ring, out.baseAddress, Int32(outFrames))
            }
            resamplePos = p - Double(frames)
            prevL = src[(frames - 1) * 2]
            prevR = src[(frames - 1) * 2 + 1]
        }
    }
}

/// Lets the browser talk to the core without keeping it alive forever.
final class WeakMessageHandler: NSObject, WKScriptMessageHandler {
    weak var target: WKScriptMessageHandler?
    init(_ target: WKScriptMessageHandler) { self.target = target }
    func userContentController(_ userContentController: WKUserContentController, didReceive message: WKScriptMessage) {
        target?.userContentController(userContentController, didReceive: message)
    }
}
