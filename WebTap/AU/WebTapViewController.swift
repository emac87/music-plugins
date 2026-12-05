import CoreAudioKit
import AudioToolbox
import UIKit
import WebKit

/// A plain view that reports when it joins or leaves a window (the plugin window opening and closing).
final class HolderView: UIView {
    var onWindowChange: ((UIWindow?) -> Void)?
    override func didMoveToWindow() {
        super.didMoveToWindow()
        onWindowChange?(window)
    }
}

/// The plugin's window in the DAW: an address bar, a status line, and the browser.
public class WebTapViewController: AUViewController, AUAudioUnitFactory, UITextFieldDelegate {
    private var audioUnit: WebTapAudioUnit?
    private let backButton = UIButton(type: .system)
    private let homeButton = UIButton(type: .system)
    private let reloadButton = UIButton(type: .system)
    private let addressField = UITextField()
    private let statusLabel = UILabel()
    private let sourcePicker = UISegmentedControl(items: ["Page", "Broadcast"])
    private let webHolder = HolderView()
    private let shieldButton = UIButton(type: .system)
    private var timer: Timer?
    private var attached = false

    private let ink = UIColor(red: 0.047, green: 0.063, blue: 0.086, alpha: 1)
    private let accent = UIColor(red: 0.37, green: 0.83, blue: 1, alpha: 1)

    public override func viewDidLoad() {
        super.viewDidLoad()
        view.backgroundColor = ink
        preferredContentSize = CGSize(width: 480, height: 640)

        func style(_ b: UIButton, _ symbol: String, _ action: Selector) {
            b.setImage(UIImage(systemName: symbol), for: .normal)
            b.tintColor = accent
            b.addTarget(self, action: action, for: .touchUpInside)
            b.widthAnchor.constraint(equalToConstant: 36).isActive = true
        }
        style(backButton, "chevron.left", #selector(goBack))
        style(homeButton, "house", #selector(goHome))
        style(reloadButton, "arrow.clockwise", #selector(reload))
        style(shieldButton, "shield.lefthalf.filled", #selector(toggleAds))

        addressField.placeholder = "Search or type an address"
        addressField.attributedPlaceholder = NSAttributedString(string: "Search or type an address",
            attributes: [.foregroundColor: UIColor(white: 0.55, alpha: 1)])
        addressField.textColor = .white
        addressField.font = .systemFont(ofSize: 15)
        addressField.backgroundColor = UIColor(red: 0.08, green: 0.11, blue: 0.15, alpha: 1)
        addressField.layer.cornerRadius = 9
        addressField.leftView = UIView(frame: CGRect(x: 0, y: 0, width: 10, height: 10))
        addressField.leftViewMode = .always
        addressField.keyboardType = .webSearch
        addressField.autocapitalizationType = .none
        addressField.autocorrectionType = .no
        addressField.returnKeyType = .go
        addressField.clearButtonMode = .whileEditing
        addressField.delegate = self
        addressField.heightAnchor.constraint(equalToConstant: 36).isActive = true

        let bar = UIStackView(arrangedSubviews: [backButton, homeButton, addressField, shieldButton, reloadButton])
        bar.axis = .horizontal
        bar.spacing = 4
        bar.alignment = .center

        sourcePicker.selectedSegmentIndex = 0
        sourcePicker.selectedSegmentTintColor = accent
        sourcePicker.setTitleTextAttributes([.foregroundColor: UIColor.white, .font: UIFont.systemFont(ofSize: 12, weight: .semibold)], for: .normal)
        sourcePicker.setTitleTextAttributes([.foregroundColor: UIColor.black, .font: UIFont.systemFont(ofSize: 12, weight: .semibold)], for: .selected)
        sourcePicker.addTarget(self, action: #selector(sourceChanged), for: .valueChanged)
        sourcePicker.heightAnchor.constraint(equalToConstant: 28).isActive = true

        statusLabel.font = .systemFont(ofSize: 12, weight: .medium)
        statusLabel.textColor = UIColor(white: 0.7, alpha: 1)
        statusLabel.numberOfLines = 7
        statusLabel.text = "Starting…"

        webHolder.backgroundColor = ink
        webHolder.onWindowChange = { [weak self] window in
            guard let self = self else { return }
            if let window = window {
                self.audioUnit?.core.lastScene = window.windowScene
                self.attachIfReady()
            } else {
                // The plugin window closed: keep the page alive off screen so the sound carries on.
                self.attached = false
                let core = self.audioUnit?.core
                DispatchQueue.main.async { if self.webHolder.window == nil { core?.park() } }
            }
        }

        let stack = UIStackView(arrangedSubviews: [bar, sourcePicker, statusLabel, webHolder])
        stack.axis = .vertical
        stack.spacing = 6
        stack.translatesAutoresizingMaskIntoConstraints = false
        view.addSubview(stack)
        let guide = view.safeAreaLayoutGuide
        NSLayoutConstraint.activate([
            stack.topAnchor.constraint(equalTo: guide.topAnchor, constant: 6),
            stack.leadingAnchor.constraint(equalTo: guide.leadingAnchor, constant: 8),
            stack.trailingAnchor.constraint(equalTo: guide.trailingAnchor, constant: -8),
            stack.bottomAnchor.constraint(equalTo: view.bottomAnchor),
        ])
        attachIfReady()
    }

    public func createAudioUnit(with componentDescription: AudioComponentDescription) throws -> AUAudioUnit {
        let unit = try WebTapAudioUnit(componentDescription: componentDescription, options: [])
        audioUnit = unit
        DispatchQueue.main.async { self.attachIfReady() }
        return unit
    }

    /// Puts the plugin's browser into this window once both the window and the plugin exist.
    private func attachIfReady() {
        guard isViewLoaded, !attached, webHolder.window != nil, let core = audioUnit?.core else { return }
        attached = true
        let web = core.ensureWebView()
        web.autoresizingMask = []
        web.translatesAutoresizingMaskIntoConstraints = false
        webHolder.addSubview(web)
        NSLayoutConstraint.activate([
            web.topAnchor.constraint(equalTo: webHolder.topAnchor),
            web.bottomAnchor.constraint(equalTo: webHolder.bottomAnchor),
            web.leadingAnchor.constraint(equalTo: webHolder.leadingAnchor),
            web.trailingAnchor.constraint(equalTo: webHolder.trailingAnchor),
        ])
        core.unpark()
        core.onForeground = { [weak self] in
            // The window is back: take the browser out of the off-screen window again.
            guard let self = self else { return }
            self.attached = false
            self.attachIfReady()
        }
        core.onChange = { [weak self] in self?.refreshBar() }
        refreshBar()
        timer?.invalidate()
        timer = Timer.scheduledTimer(withTimeInterval: 0.4, repeats: true) { [weak self] _ in self?.refreshStatus() }
    }

    deinit { timer?.invalidate() }

    private func refreshBar() {
        guard let core = audioUnit?.core else { return }
        if !addressField.isFirstResponder { addressField.text = core.displayAddress }
        backButton.isEnabled = core.webView?.canGoBack ?? false
        sourcePicker.selectedSegmentIndex = core.broadcastMode ? 1 : 0
        shieldButton.setImage(UIImage(systemName: core.adBlockOn ? "shield.lefthalf.filled" : "shield.slash"), for: .normal)
        shieldButton.tintColor = core.adBlockOn ? accent : UIColor(white: 0.55, alpha: 1)
    }

    private func refreshStatus() {
        guard let core = audioUnit?.core else { return }
        let outPeak = tapring_take_peak(core.ring)
        var line: String
        if core.broadcastMode {
            if core.broadcastPipe == nil {
                line = "Broadcast is not available in this build."
                statusLabel.textColor = UIColor(white: 0.7, alpha: 1)
            } else if core.isBroadcastRunning {
                line = "● Broadcast is going to the DAW. It hears everything the phone plays, this DAW included: mute this channel's output or it will echo."
                statusLabel.textColor = accent
            } else {
                line = "○ Start the broadcast: open Control Center, hold Screen Recording, pick Web Tap, Start Broadcast. Ring/silent switch must be on ring."
                statusLabel.textColor = UIColor(white: 0.7, alpha: 1)
            }
        } else if core.isFlowing {
            let khz = String(format: "%.1f", core.sourceRate / 1000)
            line = "● Sound is going to the DAW  ·  \(khz) kHz  ·  \(core.bufferedMilliseconds) ms waiting"
            if outPeak <= 0 { line += "  ·  but it is silent (player muted, or the DAW is not running audio)" }
            statusLabel.textColor = accent
        } else {
            line = "○ Waiting for sound from the page"
            statusLabel.textColor = UIColor(white: 0.7, alpha: 1)
        }
        if !core.lastLog.isEmpty { line += "\n" + core.lastLog }
        if !core.closedReport.isEmpty, CACurrentMediaTime() - core.closedReportTime < 120 { line += "\n" + core.closedReport }
        statusLabel.text = line
    }

    @objc private func sourceChanged() { audioUnit?.core.setBroadcastMode(sourcePicker.selectedSegmentIndex == 1) }
    @objc private func toggleAds() {
        guard let core = audioUnit?.core else { return }
        core.setAdBlock(!core.adBlockOn)
        refreshBar()
    }
    @objc private func goBack() { audioUnit?.core.webView?.goBack() }
    @objc private func goHome() { audioUnit?.core.load(WebTapCore.startAddress) }
    @objc private func reload() { audioUnit?.core.webView?.reload() }

    public func textFieldShouldReturn(_ textField: UITextField) -> Bool {
        audioUnit?.core.load(textField.text ?? "")
        textField.resignFirstResponder()
        return true
    }
}
