import SwiftUI

/// Mac container app: launching it registers the Audio Unit; it also previews patterns on its own.
@main
struct LockstepApp: App {
    @StateObject private var engine = LockstepEngine(standalone: true)
    var body: some Scene {
        WindowGroup("Lockstep") {
            ContainerView(engine: engine)
                .frame(minWidth: 900, minHeight: 640)
                .onAppear {
                    // Test hook: `open Lockstep.app --args -demoParts` starts with extra parts.
                    if CommandLine.arguments.contains("-demoParts") && engine.parts.count == 3 {
                        engine.addPart(.melody); engine.addPart(.drums); engine.addPart(.bass)
                    }
                }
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
            Text("One Lockstep can drive several plug-ins: leave Plays on All parts and route each part by its MIDI channel or its own MIDI output (AUM, Loopy Pro). In Logic, use one Lockstep per track (Plays: one part), all on Link A.")
                .font(.caption).foregroundColor(.secondary)
                .padding(8).frame(maxWidth: .infinity).background(Color.black)
        }
    }
}
