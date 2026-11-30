import SwiftUI

// MARK: - Looks for each sound

extension Articulation {
    /// The silly creature or thing that plays this sound on the bridge.
    var glyph: String {
        switch self {
        case .kick: return "🧌"
        case .kick2: return "👶"
        case .snare: return "🚗"
        case .snareRimshot: return "🚕"
        case .sideStick: return "🛻"
        case .snare2: return "🚌"
        case .clap: return "👏"
        case .hihatClosed: return "🐦"
        case .hihatHalf: return "🦜"
        case .hihatOpen: return "🦚"
        case .hihatPedal: return "🦩"
        case .tom1: return "🐸"
        case .tom2: return "🐢"
        case .tom3: return "🦆"
        case .tom4: return "🐊"
        case .tom5: return "🦛"
        case .tom6: return "🐋"
        case .crash1: return "🌕"
        case .crash2: return "🌝"
        case .ride: return "🪩"
        case .rideBell: return "🔔"
        case .ride2: return "🛸"
        case .china: return "🥡"
        case .splash: return "💦"
        case .crash1Choke, .crash2Choke: return "✊"
        case .cowbell: return "🐄"
        case .tambourine: return "🌀"
        case .maracas: return "🎊"
        case .whistleShort, .whistleLong: return "😗"
        case .triangleMute, .triangleOpen: return "🔺"
        case .claves, .woodblockHigh, .woodblockLow: return "🪵"
        case .bongoHigh, .bongoLow, .congaMuteHigh, .congaOpenHigh, .congaLow: return "🐡"
        default: return "🐟"
        }
    }

    var shortName: String {
        switch self {
        case .snareRimshot: return "Rimshot"
        case .hihatClosed: return "Hat closed"
        case .hihatHalf: return "Hat half"
        case .hihatOpen: return "Hat open"
        case .hihatPedal: return "Hat pedal"
        case .tom1: return "Tom 1"
        case .tom5: return "Floor 1"
        case .tom6: return "Floor 2"
        case .rideBell: return "Bell"
        default: return name
        }
    }

    var bridgeColor: Color {
        switch group {
        case .kick: return Color(red: 0.95, green: 0.35, blue: 0.20)
        case .snare: return Color(red: 0.15, green: 0.70, blue: 0.85)
        case .hihat: return Color(red: 0.95, green: 0.75, blue: 0.10)
        case .toms: return Color(red: 0.30, green: 0.75, blue: 0.35)
        case .cymbals: return Color(red: 0.80, green: 0.55, blue: 0.95)
        case .percussion: return Color(red: 0.95, green: 0.40, blue: 0.65)
        }
    }
}

/// "C1"-style note name without the number.
func shortNoteName(_ n: Int) -> String {
    let names = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
    guard (0...127).contains(n) else { return "–" }
    return "\(names[n % 12])\(n / 12 - 2)"
}

// MARK: - One sound button

struct SoundButton: View {
    @ObservedObject var engine: DrumBridgeEngine
    let a: Articulation
    var size: CGFloat = 56
    var wide: CGFloat = 1          // >1 = car-shaped
    var pulse: CGFloat = 1
    var flash = false
    var tap: () -> Void

    var body: some View {
        let target = engine.learnTarget == a
        let auto = engine.autoTarget == a
        let hot = target || auto
        let playable = Compiler.resolve(a, in: engine.plugin) != nil
        let shape = RoundedRectangle(cornerRadius: wide > 1 ? size * 0.28 : size / 2, style: .continuous)
        VStack(spacing: 0) {
            Text(a.glyph).font(.system(size: size * 0.40))
            Text(a.shortName)
                .font(.system(size: max(9, size * 0.16), weight: .heavy, design: .rounded))
                .lineLimit(1).minimumScaleFactor(0.5)
            Text(engine.padLabel(for: a) ?? "no pad")
                .font(.system(size: max(8, size * 0.13), weight: .semibold, design: .monospaced))
                .opacity(0.8)
        }
        .padding(.horizontal, 3)
        .foregroundColor(.white)
        .frame(width: size * wide, height: size)
        .background(shape.fill(LinearGradient(colors: [a.bridgeColor, a.bridgeColor.opacity(0.55)],
                                               startPoint: .top, endPoint: .bottom)))
        .overlay(shape.stroke(flash ? Color.green : (hot ? Color.yellow : Color.white.opacity(0.5)),
                              lineWidth: hot || flash ? 4 : 1.5))
        .shadow(color: flash ? .green : (hot ? .yellow : .black.opacity(0.5)), radius: hot || flash ? 14 : 3)
        .scaleEffect(auto ? pulse : (target ? 1.08 : 1))
        .opacity(playable ? 1 : 0.4)
        .contentShape(shape)
        .onTapGesture(perform: tap)
        .help("\(a.name): click to hear it. With the brain lit, click it and then hit its pad.")
        .contextMenu {
            Button("Learn this pad") { engine.learnTarget = a }
            if let r = Compiler.resolve(a, in: engine.plugin) {
                Button("Play it (\(shortNoteName(r.note)))") { engine.audition(note: r.note) }
            }
            Button("Forget its pads") { engine.clearPads(for: a) }
        }
    }
}

// MARK: - The bridge

/// The front page: every sound is a button on a very weird bridge. The giant brain learns pads.
struct BridgeView: View {
    @ObservedObject var engine: DrumBridgeEngine
    var openWires: () -> Void

    @State private var armed = false          // brain clicked, waiting for a sound button
    @State private var showPresets = false
    @State private var showFish = false
    @State private var pulse: CGFloat = 1
    @State private var flash: Articulation?

    static let W: CGFloat = 820, H: CGFloat = 560

    var body: some View {
        GeometryReader { geo in
            let s = min(geo.size.width / Self.W, geo.size.height / Self.H)
            scene
                .frame(width: Self.W, height: Self.H)
                .scaleEffect(s)
                .frame(width: geo.size.width, height: geo.size.height)
        }
        .background(Color(red: 0.08, green: 0.03, blue: 0.16))
        .onChange(of: engine.beatTick) { _ in kickPulse() }
        .onChange(of: engine.learnCount) { _ in
            flash = engine.lastLearned
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.8) { flash = nil }
        }
        .onChange(of: engine.learnTarget) { t in if t != nil { armed = false } }
    }

    // MARK: Layout (fixed 820 x 560 canvas, scaled to fit)

    private var scene: some View {
        ZStack {
            TimelineView(.periodic(from: .now, by: 1.0 / 20)) { tl in
                Canvas { ctx, _ in drawWorld(ctx, t: tl.date.timeIntervalSinceReferenceDate) }
            }
            .allowsHitTesting(false)

            // Top bar
            Group {
            presetSign.position(x: 165, y: 24)
            Text("DRUMBRIDGE")
                .font(.system(size: 24, weight: .black, design: .rounded))
                .foregroundStyle(LinearGradient(colors: [.yellow, .pink, .cyan], startPoint: .leading, endPoint: .trailing))
                .rotationEffect(.degrees(-3))
                .shadow(color: .black, radius: 2)
                .position(x: 410, y: 20)
            Button(action: openWires) {
                Text("🔧 Wires").font(.system(size: 12, weight: .bold, design: .rounded))
            }
            .help("The nerdy note-by-note editor, settings and MIDI monitor")
            .position(x: 770, y: 24)
            Button { UserDefaults.standard.set("studio", forKey: "DrumBridge.look") } label: {
                Text("✨ Studio").font(.system(size: 12, weight: .bold, design: .rounded))
            }
            .help("Switch to the new Studio look")
            .position(x: 680, y: 24)
            status.position(x: 410, y: 50)
            }

            // Hi-hat birds perched on the towers
            Group {
            sound(.hihatClosed, 172, 86, 50)
            sound(.hihatPedal, 228, 86, 50)
            sound(.hihatHalf, 592, 86, 50)
            sound(.hihatOpen, 648, 86, 50)
            }
            Group {

            // Cymbals hanging off the cables
            sound(.crash1, 125, 250, 56)
            sound(.crash2, 695, 250, 56)
            sound(.ride, 268, 180, 56)
            sound(.splash, 322, 178, 46)
            sound(.ride2, 498, 178, 46)
            sound(.rideBell, 552, 180, 56)
            sound(.china, 765, 205, 52)
            }

            brain.position(x: 410, y: 225)

            // Snare cars driving on the deck
            Group {
            sound(.snare, 250, 310, 40, wide: 1.6)
            sound(.snareRimshot, 330, 310, 40, wide: 1.6)
            sound(.sideStick, 410, 310, 40, wide: 1.6)
            sound(.clap, 490, 310, 40, wide: 1.6)
            sound(.snare2, 570, 310, 40, wide: 1.6)

            // The kick troll lives under the bridge
            sound(.kick, 130, 440, 118)
            sound(.kick2, 240, 470, 60)
            }
            Group {

            // Tom stepping stones across the river
            sound(.tom1, 320, 500, 52)
            sound(.tom2, 395, 500, 54)
            sound(.tom3, 470, 500, 58)
            sound(.tom4, 552, 500, 62)
            sound(.tom5, 637, 500, 68)
            sound(.tom6, 730, 498, 74)
            }

            Button { showFish.toggle() } label: {
                Text(showFish ? "🐟 Hide fish" : "🐟 Percussion")
                    .font(.system(size: 12, weight: .bold, design: .rounded))
            }
            .position(x: 60, y: 540)

            if showFish { fishMarket.position(x: 410, y: 470) }
        }
    }

    private func sound(_ a: Articulation, _ x: CGFloat, _ y: CGFloat, _ size: CGFloat, wide: CGFloat = 1) -> some View {
        SoundButton(engine: engine, a: a, size: size, wide: wide, pulse: pulse, flash: flash == a) { tapSound(a) }
            .position(x: x, y: y)
    }

    private var fishMarket: some View {
        let fish = Articulation.allCases.filter { $0.group == .percussion }
        return ScrollView(.horizontal, showsIndicators: true) {
            HStack(spacing: 8) {
                ForEach(fish) { a in
                    SoundButton(engine: engine, a: a, size: 58, pulse: pulse, flash: flash == a) { tapSound(a) }
                }
            }
            .padding(10)
        }
        .frame(width: 790, height: 84)
        .background(RoundedRectangle(cornerRadius: 16).fill(Color(red: 0.02, green: 0.2, blue: 0.35).opacity(0.92)))
        .overlay(RoundedRectangle(cornerRadius: 16).stroke(Color.cyan.opacity(0.6), lineWidth: 2))
    }

    // MARK: Brain

    private var brainBusy: Bool { armed || engine.learnTarget != nil || engine.autoLearn }

    private var brain: some View {
        let busy = brainBusy
        return ZStack {
            Circle().fill(RadialGradient(colors: [Color(red: 1, green: 0.55, blue: 0.75), Color(red: 0.45, green: 0.05, blue: 0.40)],
                                         center: .center, startRadius: 4, endRadius: 70))
            Circle().stroke(busy ? Color.yellow : Color.white.opacity(0.35), lineWidth: busy ? 5 : 2)
            Image(systemName: "brain")
                .font(.system(size: 64, weight: .bold))
                .foregroundStyle(LinearGradient(colors: [.white, Color(red: 1, green: 0.75, blue: 0.85)], startPoint: .top, endPoint: .bottom))
                .offset(y: -6)
            // googly eyes
            HStack(spacing: 14) { googly; googly }.offset(y: 4)
            Text(engine.autoLearn ? "AUTO" : "LEARN")
                .font(.system(size: 13, weight: .black, design: .rounded))
                .foregroundColor(.white)
                .offset(y: 46)
        }
        .frame(width: 132, height: 132)
        .shadow(color: busy ? .pink : .black.opacity(0.4), radius: busy ? 24 : 6)
        .scaleEffect(engine.autoLearn ? pulse : (busy ? 1.06 : 1))
        .contentShape(Circle())
        .onTapGesture(count: 2) {
            if engine.autoLearn { engine.stopAutoLearn() } else { armed = false; engine.startAutoLearn() }
        }
        .onTapGesture {
            if engine.autoLearn { engine.stopAutoLearn() }
            else if armed || engine.learnTarget != nil { armed = false; engine.learnTarget = nil }
            else { armed = true }
        }
        .help("Click: learn one pad (then click a sound and hit its pad). Double-click: auto-learn the whole kit in time. Click again to stop.")
    }

    private var googly: some View {
        ZStack {
            Circle().fill(Color.white).frame(width: 18, height: 18)
            Circle().fill(Color.black).frame(width: 8, height: 8)
                .offset(x: engine.autoLearn ? (engine.beatInBar % 2 == 0 ? -4 : 4) : 2, y: brainBusy ? -3 : 3)
        }
    }

    private func kickPulse() {
        pulse = engine.beatInBar == 0 ? 1.22 : 1.1
        DispatchQueue.main.async {
            withAnimation(.easeOut(duration: 0.28)) { pulse = 1 }
        }
    }

    private func tapSound(_ a: Articulation) {
        if armed || engine.learnTarget != nil {
            engine.learnTarget = a
            armed = false
        } else if engine.autoLearn {
            engine.jumpAutoLearn(to: a)
        } else if let r = Compiler.resolve(a, in: engine.plugin) {
            engine.audition(note: r.note)
        }
    }

    // MARK: Status pill

    private var status: some View {
        HStack(spacing: 8) {
            if engine.autoLearn, let a = engine.autoTarget {
                Text("🧠 Hit the pad for \(a.glyph) \(a.name.uppercased())  (\(engine.autoIndex + 1)/\(engine.autoQueue.count))")
                Button("Skip ⏭") { engine.skipAutoLearn() }.buttonStyle(.borderless)
            } else if let a = engine.learnTarget {
                Text("🧠 Hit a pad for \(a.glyph) \(a.name)…  (click the brain to cancel)")
            } else if armed {
                Text("🧠 Brain on! Click a sound, then hit its pad")
            } else {
                Text("Click a sound to hear it · click the brain to learn · double-click it to learn the whole kit")
            }
        }
        .font(.system(size: 12, weight: .bold, design: .rounded))
        .foregroundColor(.white)
        .padding(.horizontal, 12).padding(.vertical, 4)
        .background(Capsule().fill(Color.black.opacity(0.45)))
    }

    // MARK: Preset sign

    private var presetSign: some View {
        Button { showPresets.toggle() } label: {
            HStack(spacing: 4) {
                Text("🪧")
                Text("\(engine.device.name) → \(engine.plugin.name)").lineLimit(1).truncationMode(.middle)
                Text("▾")
            }
            .font(.system(size: 11, weight: .bold, design: .rounded))
            .frame(maxWidth: 290)
        }
        .help("Pick, write or learn a map preset")
        .popover(isPresented: $showPresets, arrowEdge: .bottom) {
            PresetMenu(engine: engine, openWires: openWires) { showPresets = false }
        }
    }

    // MARK: World drawing

    private func mainCableY(_ x: Double) -> Double {
        let u = (x - 200) / 420
        return (1 - u) * (1 - u) * 110 + 2 * u * (1 - u) * 190 + u * u * 110
    }

    private func drawWorld(_ ctx: GraphicsContext, t: Double) {
        let W = Double(Self.W), H = Double(Self.H)

        // Sky
        ctx.fill(Path(CGRect(x: 0, y: 0, width: W, height: H)),
                 with: .linearGradient(Gradient(colors: [Color(red: 0.10, green: 0.03, blue: 0.22),
                                                         Color(red: 0.45, green: 0.10, blue: 0.45),
                                                         Color(red: 0.98, green: 0.50, blue: 0.35)]),
                                       startPoint: .zero, endPoint: CGPoint(x: 0, y: 400)))
        for i in 0..<45 {
            let x = Double((i * 97 + 13) % 820), y = Double((i * 53 + 7) % 250)
            let a = 0.35 + 0.35 * sin(t * 2 + Double(i))
            ctx.fill(Path(ellipseIn: CGRect(x: x, y: y, width: 2.2, height: 2.2)), with: .color(.white.opacity(a)))
        }

        // The moon has an eye, and it is watching the brain
        let moon = CGPoint(x: 52, y: 118)
        ctx.fill(Path(ellipseIn: CGRect(x: moon.x - 30, y: moon.y - 30, width: 60, height: 60)), with: .color(Color(red: 1, green: 0.95, blue: 0.7)))
        ctx.fill(Path(ellipseIn: CGRect(x: moon.x - 13, y: moon.y - 9, width: 26, height: 18)), with: .color(.white))
        let look = 5 + sin(t * 0.7) * 1.5
        ctx.fill(Path(ellipseIn: CGRect(x: moon.x - 5 + look, y: moon.y - 4 + 2, width: 9, height: 9)), with: .color(.black))

        // River
        let riverTop = 400.0
        ctx.fill(Path(CGRect(x: 0, y: riverTop, width: W, height: H - riverTop)),
                 with: .linearGradient(Gradient(colors: [Color(red: 0.05, green: 0.45, blue: 0.55), Color(red: 0.02, green: 0.10, blue: 0.30)]),
                                       startPoint: CGPoint(x: 0, y: riverTop), endPoint: CGPoint(x: 0, y: H)))
        for k in 0..<6 {
            var p = Path()
            let base = riverTop + 10 + Double(k) * 26
            p.move(to: CGPoint(x: 0, y: base))
            for x in stride(from: 0.0, through: W, by: 10) {
                p.addLine(to: CGPoint(x: x, y: base + 4 * sin(x / 28 + t * 2 + Double(k))))
            }
            ctx.stroke(p, with: .color(.white.opacity(0.13)), lineWidth: 2)
        }

        // The bridge stands on giant chicken legs
        for lx in [200.0, 620.0] {
            let sway = 3 * sin(t * 1.3 + lx)
            var leg = Path()
            leg.move(to: CGPoint(x: lx, y: 352))
            leg.addLine(to: CGPoint(x: lx + 16 + sway, y: 412))
            leg.addLine(to: CGPoint(x: lx, y: 472))
            ctx.stroke(leg, with: .color(Color(red: 1, green: 0.6, blue: 0.1)), style: StrokeStyle(lineWidth: 12, lineCap: .round, lineJoin: .round))
            for dx in [-28.0, 0, 28] {
                var toe = Path()
                toe.move(to: CGPoint(x: lx, y: 472))
                toe.addLine(to: CGPoint(x: lx + dx, y: 490 + (dx == 0 ? 4 : 0)))
                ctx.stroke(toe, with: .color(Color(red: 1, green: 0.6, blue: 0.1)), style: StrokeStyle(lineWidth: 7, lineCap: .round))
            }
        }

        // Towers
        for tx in [200.0, 620.0] {
            ctx.fill(Path(roundedRect: CGRect(x: tx - 13, y: 108, width: 26, height: 244), cornerRadius: 5),
                     with: .color(Color(red: 0.32, green: 0.22, blue: 0.42)))
            for wy in stride(from: 130.0, through: 300, by: 34) {
                ctx.fill(Path(CGRect(x: tx - 5, y: wy, width: 10, height: 14)), with: .color(Color.yellow.opacity(0.35 + 0.3 * sin(t * 3 + wy))))
            }
        }

        // Cables
        let cable = Color(red: 0.9, green: 0.85, blue: 1)
        var main = Path()
        main.move(to: CGPoint(x: 200, y: 110))
        main.addQuadCurve(to: CGPoint(x: 620, y: 110), control: CGPoint(x: 410, y: 190))
        var left = Path()
        left.move(to: CGPoint(x: 200, y: 110))
        left.addQuadCurve(to: CGPoint(x: 0, y: 330), control: CGPoint(x: 110, y: 260))
        var right = Path()
        right.move(to: CGPoint(x: 620, y: 110))
        right.addQuadCurve(to: CGPoint(x: 820, y: 330), control: CGPoint(x: 710, y: 260))
        for p in [main, left, right] { ctx.stroke(p, with: .color(cable), lineWidth: 4) }
        for x in stride(from: 230.0, through: 590, by: 30) where abs(x - 410) > 70 {
            var s = Path()
            s.move(to: CGPoint(x: x, y: mainCableY(x)))
            s.addLine(to: CGPoint(x: x, y: 330))
            ctx.stroke(s, with: .color(cable.opacity(0.35)), lineWidth: 1.2)
        }
        // Strings holding the brain and the hanging cymbals
        let hangs: [(Double, Double, Double)] = [(410, 150, 160), (268, mainCableY(268), 152), (322, mainCableY(322), 155),
                                                 (498, mainCableY(498), 155), (552, mainCableY(552), 152),
                                                 (125, 222, 222), (695, 222, 222)]
        for (x, y0, y1) in hangs {
            var s = Path()
            s.move(to: CGPoint(x: x, y: y0))
            s.addLine(to: CGPoint(x: x, y: y1))
            ctx.stroke(s, with: .color(cable.opacity(0.8)), lineWidth: 2)
        }
        // China is a kite tied to the right cable
        var kite = Path()
        kite.move(to: CGPoint(x: 765, y: 230))
        kite.addQuadCurve(to: CGPoint(x: 735, y: 285), control: CGPoint(x: 770, y: 265 + 6 * sin(t * 2)))
        ctx.stroke(kite, with: .color(cable.opacity(0.7)), lineWidth: 1.5)

        // Deck with a moving centre line
        ctx.fill(Path(CGRect(x: 0, y: 330, width: W, height: 22)), with: .color(Color(red: 0.15, green: 0.10, blue: 0.20)))
        let shift = (t * 30).truncatingRemainder(dividingBy: 40)
        for x in stride(from: -40.0 + shift, through: W, by: 40) {
            ctx.fill(Path(CGRect(x: x, y: 340, width: 20, height: 3)), with: .color(.yellow.opacity(0.8)))
        }
    }
}

// MARK: - Preset menu

/// Select, write or learn a map preset.
struct PresetMenu: View {
    @ObservedObject var engine: DrumBridgeEngine
    var openWires: () -> Void
    var close: () -> Void
    @State private var newName = ""

    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            Text("🪧 Map presets").font(.headline)
            HStack(alignment: .top, spacing: 14) {
                list(title: "🎛 Your controller",
                     items: engine.config.allDevices.map { ($0.id, $0.name, $0.builtIn) },
                     selected: engine.config.deviceID,
                     pick: { engine.config.deviceID = $0 },
                     delete: { engine.deleteCustomDevice(id: $0) })
                list(title: "🥁 Drum plugin",
                     items: engine.config.allPlugins.map { ($0.id, $0.name, $0.builtIn) },
                     selected: engine.config.pluginID,
                     pick: { engine.config.pluginID = $0 },
                     delete: { engine.deleteCustomPlugin(id: $0) })
            }
            Divider()
            Text("Make your own").font(.subheadline.bold())
            TextField("Name it, e.g. My KeyLab pads", text: $newName).textFieldStyle(.roundedBorder)
            HStack {
                Button("✍️ Write it") {
                    engine.newDevice(named: name, empty: false)
                    close(); openWires()
                }
                Button("🧠 Learn it") {
                    engine.newDevice(named: name, empty: true)
                    engine.startAutoLearn()
                    close()
                }
                Spacer()
                Button("Save as default") { engine.saveAsDefault() }
            }
            Text("Write: copies the current controller map and opens the wires to edit it note by note. Learn: starts empty; the brain plays each sound in time and you hit the pad you want for it.")
                .font(.caption).foregroundColor(.secondary).fixedSize(horizontal: false, vertical: true)
        }
        .padding(14)
        .frame(width: 480)
    }

    private var name: String {
        let n = newName.trimmingCharacters(in: .whitespaces)
        return n.isEmpty ? "My pads \(engine.config.customDevices.count + 1)" : n
    }

    private func list(title: String, items: [(String, String, Bool)], selected: String,
                      pick: @escaping (String) -> Void, delete: @escaping (String) -> Void) -> some View {
        VStack(alignment: .leading, spacing: 4) {
            Text(title).font(.subheadline.bold())
            ScrollView {
                VStack(alignment: .leading, spacing: 2) {
                    ForEach(items, id: \.0) { item in
                        HStack {
                            Button { pick(item.0) } label: {
                                HStack {
                                    Image(systemName: item.0 == selected ? "checkmark.circle.fill" : "circle")
                                    Text(item.1).lineLimit(1)
                                }
                            }
                            .buttonStyle(.borderless)
                            Spacer()
                            if !item.2 {
                                Button { delete(item.0) } label: { Image(systemName: "trash") }
                                    .buttonStyle(.borderless).help("Delete this preset")
                            }
                        }
                        .font(.callout)
                    }
                }
            }
            .frame(height: 170)
        }
        .frame(maxWidth: .infinity, alignment: .leading)
    }
}
