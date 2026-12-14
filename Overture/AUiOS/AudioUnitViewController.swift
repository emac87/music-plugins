import CoreAudioKit
import SwiftUI
import UIKit

/// Principal class of the iOS extension: creates the AU and hosts the SwiftUI editor.
public final class AudioUnitViewController: AUViewController, AUAudioUnitFactory {
    private var audioUnit: OvertureAudioUnit?
    private var host: UIHostingController<OvertureView>?

    public override func viewDidLoad() {
        super.viewDidLoad()
        view.backgroundColor = .black
        preferredContentSize = CGSize(width: 1000, height: 680)
        attachEditorIfReady()
    }

    public func createAudioUnit(with componentDescription: AudioComponentDescription) throws -> AUAudioUnit {
        let au = try OvertureAudioUnit(componentDescription: componentDescription, options: [])
        audioUnit = au
        DispatchQueue.main.async { [weak self] in
            guard let self, self.isViewLoaded else { return }
            self.attachEditorIfReady()
        }
        return au
    }

    private func attachEditorIfReady() {
        guard let au = audioUnit, host == nil else { return }
        let h = UIHostingController(rootView: OvertureView(engine: au.engine))
        addChild(h)
        h.view.frame = view.bounds
        h.view.autoresizingMask = [.flexibleWidth, .flexibleHeight]
        h.view.backgroundColor = .clear
        view.addSubview(h.view)
        h.didMove(toParent: self)
        host = h
    }
}
