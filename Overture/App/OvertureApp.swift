import SwiftUI

/// Mac app: plays and exports pieces on its own; launching it also registers the Audio Unit.
@main
struct OvertureApp: App {
    @StateObject private var engine = OvertureEngine(standalone: true)
    var body: some Scene {
        WindowGroup("Overture") {
            ContainerView(engine: engine).frame(minWidth: 820, minHeight: 640)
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
