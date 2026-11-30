import SwiftUI

// MARK: - Theme

enum Theme {
    static let bg = Color(red: 0.07, green: 0.075, blue: 0.09)
    static let panel = Color(red: 0.12, green: 0.125, blue: 0.15)
    static let line = Color.white.opacity(0.07)
    static let text = Color.white.opacity(0.9)
    static let dim = Color.white.opacity(0.45)
    static let drums = Color(red: 1.0, green: 0.55, blue: 0.2)
    static let melody = Color(red: 0.25, green: 0.85, blue: 0.95)
    static let bass = Color(red: 0.72, green: 0.48, blue: 1.0)
    static let lockGlow = Color(red: 1.0, green: 0.55, blue: 0.2).opacity(0.16)
    static func color(_ r: Role) -> Color { r == .drums ? drums : r == .melody ? melody : bass }
}

// MARK: - Main editor

public struct LockstepView: View {
    @ObservedObject var engine: LockstepEngine
    var transport: AnyView? = nil
    @State private var tab: Role? = nil

    public init(engine: LockstepEngine, transport: AnyView? = nil) {
        self.engine = engine
        self.transport = transport
    }

    /// The tab shown: the user's pick, else the part this instance plays.
    private var shown: Role { tab ?? (engine.standalone ? .drums : engine.role) }

    public var body: some View {
        ScrollView(.vertical) {
            VStack(alignment: .leading, spacing: 10) {
                header
                controls
                knobs
                actions
                partTabs
                partPanel
                footer
            }
            .padding(14)
        }
        .background(Theme.bg)
        .foregroundColor(Theme.text)
        .preferredColorScheme(.dark)
    }

    private var s: Settings { engine.settings }

    // MARK: Header: name, role, link

    private var header: some View {
        HStack(spacing: 12) {
            VStack(alignment: .leading, spacing: 0) {
                Text("LOCKSTEP").font(.system(size: 20, weight: .heavy, design: .rounded)).tracking(3)
                Text("drums + melody + bass, one groove").font(.caption2).foregroundColor(Theme.dim)
            }
            Spacer()
            if let transport { transport }
            if !engine.standalone {
                Picker("Plays", selection: $engine.role) {
                    ForEach(Role.allCases) { Text($0.title).tag($0) }
                }
                .pickerStyle(.segmented)
                .frame(width: 230)
                Menu {
                    ForEach(LinkHub.slots, id: \.self) { slot in
                        Button(slot == "Off" ? "Not linked" : "Link \(slot)") { engine.linkSlot = slot }
                    }
                } label: {
                    Label(engine.linkSlot == "Off" ? "Unlinked" : "Link \(engine.linkSlot)",
                          systemImage: engine.linkSlot == "Off" ? "link.badge.plus" : "link")
                        .padding(.horizontal, 10).padding(.vertical, 5)
                        .background(Capsule().fill(engine.linkSlot == "Off" ? Theme.panel : Theme.melody.opacity(0.25)))
                }
                .fixedSize()
            }
        }
    }

    // MARK: Style / key / scale / bars

    private var controls: some View {
        HStack(spacing: 10) {
            Menu {
                ForEach(Style.families, id: \.self) { fam in
                    Section(fam) {
                        ForEach(Style.allCases.filter { $0.family == fam }) { st in
                            Button(st.title) { engine.update { $0.style = st } }
                        }
                    }
                }
            } label: { chip("Style", s.style.title) }
            .fixedSize()
            Menu {
                ForEach(0..<12, id: \.self) { k in Button(noteNames[k]) { engine.update { $0.root = k } } }
            } label: { chip("Key", noteNames[s.root]) }
            .fixedSize()
            Menu {
                ForEach(Scale.groups, id: \.self) { g in
                    Section(g) {
                        ForEach(Scale.allCases.filter { $0.group == g }) { sc in Button(sc.title) { engine.update { $0.scale = sc } } }
                    }
                }
            } label: { chip("Scale", s.scale.title) }
            .fixedSize()
            Picker("Bars", selection: Binding(get: { s.bars }, set: { b in engine.update { $0.bars = b } })) {
                ForEach([1, 2, 4, 8], id: \.self) { Text("\($0) bar\($0 == 1 ? "" : "s")").tag($0) }
            }
            .pickerStyle(.segmented)
            .frame(maxWidth: 280)
            Spacer(minLength: 0)
        }
        .fixedSize(horizontal: false, vertical: true)
    }

    private func chip(_ title: String, _ value: String) -> some View {
        // One Text: macOS menus only render a single label line.
        Text("\(title): \(value)").font(.system(size: 13, weight: .semibold))
    }

    // MARK: Groove knobs (shared by all parts)

    private var knobs: some View {
        HStack(spacing: 16) {
            Knob(title: "Complexity", value: s.complexity) { v in engine.update { $0.complexity = v } }
            Knob(title: "Density", value: s.density) { v in engine.update { $0.density = v } }
            Knob(title: "Variation", value: s.variation) { v in engine.update { $0.variation = v } }
            Knob(title: "Interplay", value: s.interplay, left: "lock", right: "answer") { v in engine.update { $0.interplay = v } }
            Knob(title: "Swing", value: s.swing / 0.6) { v in engine.update({ $0.swing = v * 0.6 }, regenerate: false) }
            Spacer(minLength: 0)
        }
        .padding(10)
        .background(RoundedRectangle(cornerRadius: 12).fill(Theme.panel))
    }

    // MARK: Buttons

    private var actions: some View {
        HStack(spacing: 8) {
            Button { engine.generate() } label: { Label("Generate", systemImage: "dice.fill") }
                .buttonStyle(Pill(color: Theme.melody, filled: true))
            Button { engine.mutate() } label: { Label("Mutate", systemImage: "wand.and.stars") }
                .buttonStyle(Pill(color: Theme.melody))
            ForEach(Role.allCases) { r in
                Toggle(isOn: Binding(get: { s.locked(r) }, set: { v in engine.update({ $0.setLocked(r, v) }, regenerate: false) })) {
                    Label("Lock \(r.title.lowercased())", systemImage: s.locked(r) ? "lock.fill" : "lock.open")
                }
                .toggleStyle(PillToggle(color: Theme.color(r)))
                .help("Lock \(r.title.lowercased()): Generate and Mutate leave it alone")
            }
            Spacer(minLength: 0)
            ExportButton(engine: engine)
        }
    }

    // MARK: Part tabs

    private var partTabs: some View {
        HStack(spacing: 6) {
            ForEach(Role.allCases) { r in
                Button { tab = r } label: {
                    HStack(spacing: 6) {
                        Circle().fill(Theme.color(r)).frame(width: 7, height: 7)
                        Text(r.title).font(.system(size: 13, weight: .bold))
                        if !engine.standalone && engine.role == r {
                            Image(systemName: "speaker.wave.2.fill").font(.system(size: 10)).foregroundColor(Theme.color(r))
                        }
                    }
                    .padding(.horizontal, 14).padding(.vertical, 7)
                    .background(RoundedRectangle(cornerRadius: 9).fill(shown == r ? Theme.color(r).opacity(0.22) : Theme.panel))
                    .overlay(RoundedRectangle(cornerRadius: 9).stroke(shown == r ? Theme.color(r).opacity(0.7) : .clear, lineWidth: 1))
                }
                .buttonStyle(.plain)
            }
            Spacer(minLength: 0)
        }
    }

    private var partPanel: some View {
        let r = shown
        return VStack(alignment: .leading, spacing: 8) {
            HStack(spacing: 16) {
                Knob(title: "Note length", value: s.length(r), color: Theme.color(r)) { v in
                    engine.update({ $0.setLength(r, v) }, regenerate: false)
                }
                Knob(title: "Velocity", value: s.velocity(r), color: Theme.color(r)) { v in
                    engine.update({ $0.setVelocity(r, v) }, regenerate: false)
                }
                if r != .drums {
                    VStack(spacing: 4) {
                        Stepper(value: Binding(get: { r == .melody ? s.octave : s.bassOctave },
                                               set: { o in engine.update { if r == .melody { $0.octave = o } else { $0.bassOctave = o } } }),
                                in: r == .melody ? 2...6 : 0...4) {
                            Text("Oct \(r == .melody ? s.octave : s.bassOctave)").font(.system(size: 12, weight: .semibold))
                        }
                        .fixedSize()
                        Text("\(r.title.uppercased()) OCTAVE").font(.system(size: 9, weight: .bold)).foregroundColor(Theme.dim)
                    }
                }
                VStack(spacing: 4) {
                    Picker("Channel", selection: Binding(get: { s.channel(r) }, set: { engine.setChannel(r, $0) })) {
                        ForEach(1...16, id: \.self) { Text("Ch \($0)").tag($0) }
                    }
                    .labelsHidden()
                    .pickerStyle(.menu)
                    .fixedSize()
                    Text("MIDI CHANNEL").font(.system(size: 9, weight: .bold)).foregroundColor(Theme.dim)
                }
                Spacer(minLength: 0)
                Text(blurb(r)).font(.caption).foregroundColor(Theme.dim).multilineTextAlignment(.trailing)
            }
            .padding(10)
            .background(RoundedRectangle(cornerRadius: 12).fill(Theme.panel))
            if r == .drums { DrumMapPanel(engine: engine) }
            switch r {
            case .drums: DrumGridView(engine: engine)
            case .melody: PianoRollView(engine: engine, part: .melody)
            case .bass: PianoRollView(engine: engine, part: .bass)
            }
        }
    }

    private func blurb(_ r: Role) -> String {
        switch r {
        case .drums: return "Tap the grid to add or remove hits. Set which note each drum sends in Drum map."
        case .melody: return "Orange columns = kicks. Tap to add or remove notes."
        case .bass: return "Bass follows the chords and locks to the kick."
        }
    }

    private var footer: some View {
        HStack {
            let chords = engine.pattern.chordDegrees.map { chordName($0) }.joined(separator: " → ")
            Text("Chords: \(chords)").font(.caption).foregroundColor(Theme.dim)
            Spacer()
            Text(engine.standalone ? "Preview"
                 : "Drums ch \(s.drumChannel) · Melody ch \(s.melodyChannel) · Bass ch \(s.bassChannel) · \(Int(engine.hostTempo.rounded())) BPM")
                .font(.caption).foregroundColor(Theme.dim)
        }
    }

    private func chordName(_ deg: Int) -> String {
        let harm = s.scale.harmonyIntervals
        let rootPC = (s.root + harm[deg % 7]) % 12
        let third = (harm[(deg + 2) % 7] - harm[deg % 7] + 12) % 12
        let fifth = (harm[(deg + 4) % 7] - harm[deg % 7] + 12) % 12
        let q = third == 3 ? (fifth == 6 ? "dim" : "m") : (fifth == 8 ? "+" : "")
        return noteNames[rootPC] + q
    }
}

// MARK: - Drum grid

struct DrumGridView: View {
    @ObservedObject var engine: LockstepEngine
    let rowH: CGFloat = 18

    var voices: [DrumVoice] {
        var set = Set(engine.pattern.drums.map { $0.voice })
        set.formUnion([.kick, engine.settings.style.profile.snareVoice, .closedHat])
        return DrumVoice.allCases.filter { set.contains($0) }
    }

    var body: some View {
        let p = engine.pattern
        let rows = voices
        GridFrame(title: "DRUMS", color: Theme.drums, active: engine.role == .drums || engine.standalone,
                  rows: rows.map { "\($0.short) \(engine.settings.note(for: $0))" }, rowH: rowH, steps: p.totalSteps, clock: engine.clock) { stepW in
            Canvas { ctx, size in
                for (r, v) in rows.enumerated() {
                    for h in p.drums where h.voice == v {
                        let x = (CGFloat(h.step) + CGFloat(h.micro)) * stepW
                        let w = h.micro > 0 || p.drums.contains(where: { $0.step == h.step && $0.voice == v && $0.micro > 0 }) ? stepW / 3 : stepW
                        let rect = CGRect(x: x + 1.5, y: CGFloat(r) * rowH + 2, width: max(3, w - 3), height: rowH - 4)
                        ctx.fill(Path(roundedRect: rect, cornerRadius: 3),
                                 with: .color(Theme.drums.opacity(0.35 + 0.65 * Double(h.velocity) / 127)))
                    }
                }
            }
            .contentShape(Rectangle())
            .gesture(SpatialTapGesture().onEnded { e in
                let step = Int(e.location.x / stepW), r = Int(e.location.y / rowH)
                guard step >= 0, step < p.totalSteps, r >= 0, r < rows.count else { return }
                engine.toggleDrum(step: step, voice: rows[r])
            })
        }
    }
}


// MARK: - Piano roll (melody or bass)

struct PianoRollView: View {
    @ObservedObject var engine: LockstepEngine
    let part: Role
    let rowH: CGFloat = 11

    private var notes: [MelodyNote] { part == .bass ? engine.pattern.bass : engine.pattern.melody }

    var range: [Int] {
        let s = engine.settings
        let base = 12 * ((part == .bass ? s.bassOctave : s.octave) + 1) + s.root
        let ps = notes.map { Int($0.pitch) }
        // Fit the roll to the notes (at least an octave and a half tall).
        var lo = (ps.min() ?? base) - 2
        var hi = (ps.max() ?? base + 12) + 2
        while hi - lo < 18 { hi += 1; if hi - lo < 18 { lo -= 1 } }
        return Array((lo...hi).reversed())
    }

    var body: some View {
        let p = engine.pattern
        let s = engine.settings
        let pitches = range
        let ns = notes
        let color = Theme.color(part)
        let kicks = Set(p.drums.filter { $0.voice == .kick }.map { $0.step })
        let labels = pitches.map { n -> String in [0, 7].contains(((n - s.root) % 12 + 12) % 12) ? noteNames[n % 12] + "\(n / 12 - 1)" : "" }
        GridFrame(title: part.title.uppercased(), color: color, active: engine.role == part || engine.standalone,
                  rows: labels, rowH: rowH, steps: p.totalSteps, clock: engine.clock) { stepW in
            Canvas { ctx, size in
                // Shade out-of-key rows and show where the kick lands (the lock).
                for (r, n) in pitches.enumerated() where !s.scale.intervals.contains(((n - s.root) % 12 + 12) % 12) {
                    ctx.fill(Path(CGRect(x: 0, y: CGFloat(r) * rowH, width: size.width, height: rowH)), with: .color(.black.opacity(0.28)))
                }
                for k in kicks {
                    ctx.fill(Path(CGRect(x: CGFloat(k) * stepW, y: 0, width: stepW, height: size.height)), with: .color(Theme.lockGlow))
                }
                for n in ns {
                    guard let r = pitches.firstIndex(of: Int(n.pitch)) else { continue }
                    let rect = CGRect(x: CGFloat(n.step) * stepW + 1, y: CGFloat(r) * rowH + 1,
                                      width: max(4, CGFloat(n.length) * stepW - 2), height: rowH - 2)
                    ctx.fill(Path(roundedRect: rect, cornerRadius: 3),
                             with: .color(color.opacity(0.4 + 0.6 * Double(n.velocity) / 127)))
                }
            }
            .contentShape(Rectangle())
            .gesture(SpatialTapGesture().onEnded { e in
                let step = Int(e.location.x / stepW), r = Int(e.location.y / rowH)
                guard step >= 0, step < p.totalSteps, r >= 0, r < pitches.count else { return }
                engine.toggleNote(step: step, pitch: UInt8(pitches[r]), part: part)
            })
        }
    }
}

// MARK: - Shared grid chrome (labels, beat lines, playhead, horizontal scroll)

struct GridFrame<Content: View>: View {
    let title: String
    let color: Color
    let active: Bool
    let rows: [String]
    let rowH: CGFloat
    let steps: Int
    @ObservedObject var clock: PlayheadClock
    @ViewBuilder let content: (CGFloat) -> Content

    var body: some View {
        VStack(alignment: .leading, spacing: 4) {
            HStack(spacing: 6) {
                Circle().fill(color).frame(width: 7, height: 7)
                Text(title).font(.system(size: 10, weight: .heavy)).tracking(1.5)
                if active { Text("this instance plays this").font(.system(size: 9)).foregroundColor(color) }
            }
            GeometryReader { geo in
                let labelW: CGFloat = 64
                let stepW = max(16, (geo.size.width - labelW) / CGFloat(max(1, steps)))
                let h = CGFloat(rows.count) * rowH
                HStack(spacing: 0) {
                    VStack(spacing: 0) {
                        ForEach(Array(rows.enumerated()), id: \.offset) { _, name in
                            Text(name).font(.system(size: min(10, rowH - 2), weight: .medium))
                                .foregroundColor(Theme.dim).frame(width: labelW - 4, height: rowH, alignment: .trailing)
                        }
                    }
                    .frame(width: labelW)
                    ScrollView(.horizontal, showsIndicators: true) {
                        ZStack(alignment: .topLeading) {
                            Canvas { ctx, size in
                                for i in 0...steps {
                                    let x = CGFloat(i) * stepW
                                    let a = i % 16 == 0 ? 0.35 : (i % 4 == 0 ? 0.16 : 0.05)
                                    ctx.fill(Path(CGRect(x: x, y: 0, width: 1, height: size.height)), with: .color(.white.opacity(a)))
                                }
                                for r in 0...rows.count {
                                    ctx.fill(Path(CGRect(x: 0, y: CGFloat(r) * rowH, width: size.width, height: 0.5)), with: .color(Theme.line))
                                }
                            }
                            content(stepW)
                            if clock.beat >= 0 {
                                Rectangle().fill(Color.white.opacity(0.8))
                                    .frame(width: 2, height: h)
                                    .offset(x: CGFloat(clock.beat * 4) * stepW)
                            }
                        }
                        .frame(width: stepW * CGFloat(steps), height: h)
                    }
                }
            }
            .frame(height: CGFloat(rows.count) * rowH + 12)
        }
        .padding(10)
        .background(RoundedRectangle(cornerRadius: 12).fill(Theme.panel))
        .overlay(RoundedRectangle(cornerRadius: 12).stroke(active ? color.opacity(0.5) : .clear, lineWidth: 1))
    }
}

// MARK: - Controls

struct Knob: View {
    let title: String
    let value: Double
    var left: String? = nil
    var right: String? = nil
    var color: Color = Theme.melody
    let onChange: (Double) -> Void
    @State private var startValue: Double? = nil

    var body: some View {
        VStack(spacing: 4) {
            ZStack {
                Circle().trim(from: 0.125, to: 0.875).stroke(Color.white.opacity(0.12), style: StrokeStyle(lineWidth: 4, lineCap: .round))
                    .rotationEffect(.degrees(90))
                Circle().trim(from: 0.125, to: 0.125 + 0.75 * value).stroke(color, style: StrokeStyle(lineWidth: 4, lineCap: .round))
                    .rotationEffect(.degrees(90))
                Text("\(Int((value * 100).rounded()))").font(.system(size: 11, weight: .bold, design: .rounded))
            }
            .frame(width: 44, height: 44)
            .contentShape(Rectangle())
            .gesture(DragGesture(minimumDistance: 0).onChanged { g in
                if startValue == nil { startValue = value }
                let v = clampUnit((startValue ?? value) - Double(g.translation.height) / 150 + Double(g.translation.width) / 300)
                if abs(v - value) > 0.009 { onChange(v) }
            }.onEnded { _ in startValue = nil })
            Text(title.uppercased()).font(.system(size: 9, weight: .bold)).foregroundColor(Theme.dim)
            if let left, let right {
                HStack(spacing: 2) { Text(left); Text("·"); Text(right) }.font(.system(size: 8)).foregroundColor(Theme.dim)
            }
        }
    }

    private func clampUnit(_ x: Double) -> Double { min(1, max(0, x)) }
}

struct Pill: ButtonStyle {
    let color: Color
    var filled = false
    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .font(.system(size: 13, weight: .semibold))
            .padding(.horizontal, 12).padding(.vertical, 7)
            .background(Capsule().fill(filled ? color.opacity(configuration.isPressed ? 0.6 : 0.85) : color.opacity(configuration.isPressed ? 0.3 : 0.15)))
            .foregroundColor(filled ? .black : color)
    }
}

struct PillToggle: ToggleStyle {
    let color: Color
    func makeBody(configuration: Configuration) -> some View {
        Button { configuration.isOn.toggle() } label: { configuration.label }
            .buttonStyle(Pill(color: color, filled: configuration.isOn))
    }
}

struct ExportButton: View {
    @ObservedObject var engine: LockstepEngine
    var body: some View {
        #if os(macOS)
        Label("Drag MIDI", systemImage: "arrow.up.doc")
            .font(.system(size: 13, weight: .semibold))
            .padding(.horizontal, 12).padding(.vertical, 7)
            .background(Capsule().fill(Color.white.opacity(0.1)))
            .onDrag {
                if let url = engine.exportMIDI(), let p = NSItemProvider(contentsOf: url) { return p }
                return NSItemProvider()
            }
            .help("Drag into your DAW's timeline to drop both parts as MIDI regions")
        #else
        Group {
            if let url {
                ShareLink(item: url) { Label("Export MIDI", systemImage: "square.and.arrow.up") }
                    .buttonStyle(Pill(color: .white))
            }
        }
        .onAppear { url = engine.exportMIDI() }
        .onChange(of: engine.state.revision) { _ in url = engine.exportMIDI() }
        #endif
    }
    #if os(iOS)
    @State private var url: URL?
    #endif
}


// MARK: - Drum map

struct DrumMapPanel: View {
    @ObservedObject var engine: LockstepEngine
    @State private var open = false
    @State private var newName = ""

    var body: some View {
        let s = engine.settings
        VStack(alignment: .leading, spacing: 8) {
            HStack(spacing: 10) {
                Button { withAnimation(.easeInOut(duration: 0.15)) { open.toggle() } } label: {
                    HStack(spacing: 6) {
                        Image(systemName: open ? "chevron.down" : "chevron.right").font(.system(size: 11, weight: .bold))
                        Text("DRUM MAP").font(.system(size: 10, weight: .heavy)).tracking(1.5)
                        Text(s.drumMapName).font(.system(size: 12, weight: .semibold)).foregroundColor(Theme.drums)
                    }
                }
                .buttonStyle(.plain)
                Spacer()
                Menu {
                    Section("Built in") {
                        ForEach(DrumMap.builtIn) { m in Button(m.name) { engine.applyDrumMap(m) } }
                    }
                    if !engine.userDrumMaps.isEmpty {
                        Section("Yours") {
                            ForEach(engine.userDrumMaps) { m in Button(m.name) { engine.applyDrumMap(m) } }
                        }
                        Section("Delete") {
                            ForEach(engine.userDrumMaps) { m in Button("Delete \(m.name)", role: .destructive) { engine.deleteDrumMap(named: m.name) } }
                        }
                    }
                } label: { Text("Presets").font(.system(size: 12, weight: .semibold)) }
                .fixedSize()
            }
            if open {
                LazyVGrid(columns: [GridItem(.adaptive(minimum: 200), spacing: 8)], spacing: 6) {
                    ForEach(DrumVoice.allCases) { v in
                        let n = Int(s.note(for: v))
                        HStack(spacing: 6) {
                            Button { engine.audition(v) } label: {
                                Image(systemName: "speaker.wave.2.fill").font(.system(size: 11)).foregroundColor(Theme.drums)
                                    .frame(width: 24, height: 22)
                                    .background(RoundedRectangle(cornerRadius: 6).fill(Theme.drums.opacity(0.15)))
                            }
                            .buttonStyle(.plain)
                            .help("Hear \(v.short)")
                            Text(name(v)).font(.system(size: 12, weight: .semibold)).frame(width: 70, alignment: .leading)
                            Stepper(value: Binding(get: { n }, set: { engine.setDrumNote(v, $0) }), in: 0...127) {
                                Text("\(n)  \(drumNoteName(n))").font(.system(size: 12, design: .monospaced))
                                    .frame(width: 64, alignment: .leading)
                            }
                            .fixedSize()
                        }
                        .padding(.horizontal, 6).padding(.vertical, 3)
                        .background(RoundedRectangle(cornerRadius: 8).fill(Color.white.opacity(0.04)))
                    }
                }
                HStack(spacing: 8) {
                    TextField("Name this map", text: $newName)
                        .textFieldStyle(.roundedBorder)
                        .frame(maxWidth: 220)
                    Button("Save map") { engine.saveDrumMap(named: newName); newName = "" }
                        .buttonStyle(Pill(color: Theme.drums))
                        .disabled(newName.trimmingCharacters(in: .whitespaces).isEmpty)
                    Text("Tap ▶ to hear a drum; use − / + to change the note it sends.")
                        .font(.caption).foregroundColor(Theme.dim)
                }
            }
        }
        .padding(10)
        .background(RoundedRectangle(cornerRadius: 12).fill(Theme.panel))
    }

    private func name(_ v: DrumVoice) -> String {
        switch v {
        case .closedHat: return "Closed hat"
        case .openHat: return "Open hat"
        case .lowTom: return "Low tom"
        case .midTom: return "Mid tom"
        case .highTom: return "High tom"
        case .shaker: return "Shaker"
        default: return v.short
        }
    }
}
