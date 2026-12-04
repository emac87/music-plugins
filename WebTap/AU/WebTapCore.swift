import Foundation
import WebKit
import QuartzCore

/// The heart of Web Tap: owns the hidden-or-visible web browser and the pipe that carries
/// the page's sound to the audio thread. One per plugin instance.
final class WebTapCore: NSObject, WKScriptMessageHandler, WKNavigationDelegate, WKUIDelegate {
    static let startAddress = "webtap://start"

    /// The pipe: page sound goes in on the main thread, the audio thread reads it out.
    let ring: OpaquePointer = tapring_create(1 << 17)

    private(set) var webView: WKWebView?
    private(set) var hostSampleRate: Double = 48000
    private var pendingAddress: String? = WebTapCore.startAddress

    // What the screen shows
    private(set) var lastAudioTime: CFTimeInterval = 0
    private(set) var sourceRate: Double = 0
    private(set) var lastLog = ""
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

    deinit { tapring_destroy(ring) }

    func setHostSampleRate(_ rate: Double) {
        hostSampleRate = rate > 8000 ? rate : 48000
        // Gather about 90 ms before playing; never sit more than about 400 ms behind.
        tapring_set_levels(ring, Int32(hostSampleRate * 0.09), Int32(hostSampleRate * 0.4))
    }

    var isFlowing: Bool { CACurrentMediaTime() - lastAudioTime < 0.6 }
    var bufferedMilliseconds: Int { Int(Double(tapring_available(ring)) / hostSampleRate * 1000) }

    // MARK: Browser

    /// Makes the browser if it does not exist yet. Main thread only.
    @discardableResult
    func ensureWebView() -> WKWebView {
        if let wv = webView { return wv }
        let cfg = WKWebViewConfiguration()
        #if os(iOS)
        cfg.allowsInlineMediaPlayback = true
        #endif
        cfg.mediaTypesRequiringUserActionForPlayback = []
        cfg.applicationNameForUserAgent = "Version/18.0 Mobile/15E148 Safari/604.1"
        let content = WKUserContentController()
        let bundle = Bundle(for: WebTapCore.self)
        var js = "window.__webtapSR=\(Int(hostSampleRate));\n"
        if let url = bundle.url(forResource: "tap", withExtension: "js"), let text = try? String(contentsOf: url, encoding: .utf8) {
            js += text
        } else {
            lastLog = "tap.js missing from the plugin"
        }
        content.addUserScript(WKUserScript(source: js, injectionTime: .atDocumentStart, forMainFrameOnly: false))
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
        if kind == "log" {
            lastLog = (dict["m"] as? String) ?? ""
            return
        }
        guard kind == "pcm", let id = dict["id"] as? String, let b64 = dict["d"] as? String,
              let data = Data(base64Encoded: b64), data.count >= 8 else { return }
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
