import SwiftUI

/// Mac container app: launching it registers the Audio Unit; it also previews patterns on its own.
@main
struct LockstepApp: App {
    @StateObject private var engine = LockstepEngine(standalone: true)
    var body: some Scene {
        WindowGroup("Lockstep") {
            ContainerView(engine: engine)
                .frame(minWidth: 900, minHeight: 640)
        }
    }
}

struct ContainerView: View {
    @ObservedObject var engine: LockstepEngine
    @StateObject private var player: PreviewPlayer

    init(engine: LockstepEngine) {
        self.engine = engine
        _player = StateObject(wrappedValue: PreviewPlayer(engine: engine))
    }

    var body: some View {
        VStack(spacing: 0) {
            LockstepView(engine: engine, transport: AnyView(PreviewTransport(player: player)))
            Text("In Logic: add Lockstep to the MIDI FX slot of your drum track (Plays: Drums), a synth track (Plays: Melody) and a bass track (Plays: Bass), all on Link A. They share one groove.")
                .font(.caption).foregroundColor(.secondary)
                .padding(8).frame(maxWidth: .infinity).background(Color.black)
        }
    }
}
