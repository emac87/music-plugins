import SwiftUI

/// iPhone / iPad app: plays and exports pieces, sends MIDI to other apps, and carries the AUv3 for AUM, Logic and GarageBand.
@main
struct OvertureApp: App {
    @StateObject private var engine = OvertureEngine(standalone: true)
    var body: some Scene {
        WindowGroup {
            ContainerView(engine: engine)
        }
    }
}

struct ContainerView: View {
    @ObservedObject var engine: OvertureEngine
    @StateObject private var player: PreviewPlayer

    init(engine: OvertureEngine) {
        self.engine = engine
        _player = StateObject(wrappedValue: PreviewPlayer(engine: engine))
    }

    var body: some View {
        OvertureView(engine: engine,
                     transport: AnyView(PreviewTransport(player: player, engine: engine)),
                     onPartsChanged: { player.partsChanged() })
    }
}
