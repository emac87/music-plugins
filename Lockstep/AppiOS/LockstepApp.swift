import SwiftUI

/// iOS container app: hosts the Audio Unit for AUM / Logic for iPad / GarageBand and previews patterns.
@main
struct LockstepApp: App {
    @StateObject private var engine = LockstepEngine(standalone: true)
    var body: some Scene {
        WindowGroup { ContainerView(engine: engine) }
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
            Text("In AUM or Loopy Pro: load one Lockstep (Plays: All parts) and route each of its MIDI outputs, or each channel, to an instrument. Add parts with + Add part.")
                .font(.caption2).foregroundColor(.secondary)
                .padding(8).frame(maxWidth: .infinity).background(Color.black)
        }
    }
}
