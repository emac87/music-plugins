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
    @State private var tab: String? = nil

    public init(engine: LockstepEngine, transport: AnyView? = nil) {
        self.engine = engine
        self.transport = transport
    }

    /// The part shown: the user's pick, else the part this instance plays, else the first.
    private var shown: Part? {
        let ps = engine.parts
        if let t = tab, let p = ps.first(where: { $0.id == t }) { return p }
        if !engine.playsAll, let p = ps.first(where: { $0.id == engine.plays }) { return p }
        return ps.first
    }

    public var body: some View {
        ScrollView(.vertical) {
            VStack(alignment: .leading, spacing: 10) {
                header
                controls
                knobs
                actions
                partTabs
                if let part = shown { partPanel(part) }
                footer
            }
            .padding(14)
        }
        .background(Theme.bg)
        .foregroundColor(Theme.text)
        .preferredColorScheme(.dark)
    }

    private var s: Settings { engine.settings }

    // MARK: Header: name, what this instance plays, link

    private var header: some View {
        HStack(spacing: 12) {
            VStack(alignment: .leading, spacing: 0) {
                Text("LOCKSTEP").font(.system(size: 20, weight: .heavy, design: .rounded)).tracking(3)
                Text("drums + melody + bass, one groove").font(.caption2).foregroundColor(Theme.dim)
            }
            Spacer()
            if let transport { transport }
            if !engine.standalone {
                Menu {
                    Button("All parts (each on its own channel)") { engine.plays = LockstepEngine.allParts }
                    Section("Just one part (for linked copies)") {
                        ForEach(engine.parts) { p in
                            Button("\(s.name(of: p.id))  ·  ch \(p.channel)") { engine.plays = p.id }
                        }
                    }
                } label: {
                    Label(engine.playsAll ? "Plays: All parts" : "Plays: \(s.name(of: engine.plays))", systemImage: "speaker.wave.2.fill")
                        .padding(.horizontal, 10).padding(.vertical, 5)
                        .background(Capsule().fill(Theme.panel))
                }
                .fixedSize()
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
            Text("Locked parts stay as they are.").font(.caption).foregroundColor(Theme.dim)
            Spacer(minLength: 0)
            ExportButton(engine: engine)
        }
    }

    // MARK: Part tabs (+ Add part)

    private var partTabs: some View {
        ScrollView(.horizontal, showsIndicators: false) {
            HStack(spacing: 6) {
                ForEach(engine.parts) { p in
                    let c = Theme.color(p.kind)
                    let on = shown?.id == p.id
                    Button { tab = p.id } label: {
                        HStack(spacing: 6) {
                            Circle().fill(c).frame(width: 7, height: 7)
                            Text(s.name(of: p.id)).font(.system(size: 13, weight: .bold))
                            Text("ch \(p.channel)").font(.system(size: 10, weight: .semibold)).foregroundColor(Theme.dim)
                            if p.locked { Image(systemName: "lock.fill").font(.system(size: 9)).foregroundColor(c) }
                            if !engine.playsAll && engine.plays == p.id {
                                Image(systemName: "speaker.wave.2.fill").font(.system(size: 10)).foregroundColor(c)
                            }
                        }
                        .padding(.horizontal, 12).padding(.vertical, 7)
                        .background(RoundedRectangle(cornerRadius: 9).fill(on ? c.opacity(0.22) : Theme.panel))
                        .overlay(RoundedRectangle(cornerRadius: 9).stroke(on ? c.opacity(0.7) : .clear, lineWidth: 1))
                    }
                    .buttonStyle(.plain)
                }
                Menu {
                    ForEach(Role.allCases) { k in
                        Button(k.title) { if let id = engine.addPart(k) { tab = id } }
                    }
                } label: {
                    Label("Add part", systemImage: "plus")
                        .font(.system(size: 13, weight: .semibold))
                        .padding(.horizontal, 12).padding(.vertical, 7)
                        .background(RoundedRectangle(cornerRadius: 9).stroke(Color.white.opacity(0.25), style: StrokeStyle(lineWidth: 1, dash: [4, 3])))
                }
                .fixedSize()
                .disabled(!engine.canAddPart)
                .help(engine.canAddPart ? "Add a drums, melody or bass part on the next free MIDI channel" : "Up to \(Settings.maxParts) parts")
            }
        }
    }

    private func partPanel(_ part: Part) -> some View {
        let id = part.id
        let c = Theme.color(part.kind)
        return VStack(alignment: .leading, spacing: 8) {
            HStack(spacing: 16) {
                Knob(title: "Note length", value: part.length, color: c) { v in engine.updatePart(id) { $0.length = v } }
                Knob(title: "Velocity", value: part.velocity, color: c) { v in engine.updatePart(id) { $0.velocity = v } }
                if part.kind != .drums {
                    VStack(spacing: 4) {
                        Stepper(value: Binding(get: { part.octave }, set: { o in engine.updatePart(id, regenerate: true) { $0.octave = o } }),
                                in: part.kind == .melody ? 2...6 : 0...4) {
                            Text("Oct \(part.octave)").font(.system(size: 12, weight: .semibold))
                        }
                        .fixedSize()
                        Text("OCTAVE").font(.system(size: 9, weight: .bold)).foregroundColor(Theme.dim)
                    }
                }
                VStack(spacing: 4) {
                    Picker("Channel", selection: Binding(get: { part.channel }, set: { engine.setChannel(part: id, $0) })) {
                        ForEach(1...16, id: \.self) { Text("Ch \($0)").tag($0) }
                    }
                    .labelsHidden()
                    .pickerStyle(.menu)
                    .fixedSize()
                    Text("MIDI CHANNEL").font(.system(size: 9, weight: .bold)).foregroundColor(Theme.dim)
                }
                Toggle(isOn: Binding(get: { part.locked }, set: { v in engine.updatePart(id) { $0.locked = v } })) {
                    Label(part.locked ? "Locked" : "Lock", systemImage: part.locked ? "lock.fill" : "lock.open")
                }
                .toggleStyle(PillToggle(color: c))
                .help("Locked: Generate and Mutate leave this part alone")
                if engine.parts.count > 1 {
                    Button(role: .destructive) { tab = nil; engine.removePart(id) } label: { Image(systemName: "trash") }
                        .buttonStyle(Pill(color: .red))
                        .help("Remove \(s.name(of: id))")
                }
                Spacer(minLength: 0)
                Text(s.blurb(of: id)).font(.caption).foregroundColor(Theme.dim).multilineTextAlignment(.trailing)
            }
            .padding(10)
            .background(RoundedRectangle(cornerRadius: 12).fill(Theme.panel))
            if part.kind == .drums {
                DrumMapPanel(engine: engine, partID: id)
                DrumGridView(engine: engine, partID: id)
            } else {
                PianoRollView(engine: engine, partID: id)
            }
        }
    }

    private var footer: some View {
        HStack(alignment: .top) {
            let chords = engine.pattern.chordDegrees.map { chordName($0) }.joined(separator: " → ")
            Text("Chords: \(chords)").font(.caption).foregroundColor(Theme.dim)
            Spacer()
            Text(engine.standalone ? "Preview"
                 : engine.playsAll ? "All parts → MIDI out 1 (every channel) + one out per part · \(Int(engine.hostTempo.rounded())) BPM"
                 : "\(s.name(of: engine.plays)) only, ch \(s.part(engine.plays)?.channel ?? 1) · \(Int(engine.hostTempo.rounded())) BPM")
                .font(.caption).foregroundColor(Theme.dim).multilineTextAlignment(.trailing)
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
    let partID: String
    let rowH: CGFloat = 18

    var voices: [DrumVoice] {
        var set = Set(engine.pattern.hits(partID).map { $0.voice })
        if engine.settings.layer(of: partID) == 0 { set.formUnion([.kick, engine.settings.style.profile.snareVoice, .closedHat]) }
        if set.isEmpty { set = [.shaker, .rim, .highTom] }
        return DrumVoice.allCases.filter { set.contains($0) }
    }

    var body: some View {
        let p = engine.pattern
        let rows = voices
        let hits = p.hits(partID)
        let part = engine.settings.part(partID)
        GridFrame(title: engine.settings.name(of: partID).uppercased(), color: Theme.drums, active: !engine.playsAll && engine.sends(partID),
                  rows: rows.map { "\($0.short) \(part?.note(for: $0) ?? $0.gmNote)" }, rowH: rowH, steps: p.totalSteps, clock: engine.clock) { stepW in
            Canvas { ctx, size in
                for (r, v) in rows.enumerated() {
                    for h in hits where h.voice == v {
                        let x = (CGFloat(h.step) + CGFloat(h.micro)) * stepW
                        let w = h.micro > 0 || hits.contains(where: { $0.step == h.step && $0.voice == v && $0.micro > 0 }) ? stepW / 3 : stepW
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
                engine.toggleDrum(part: partID, step: step, voice: rows[r])
            })
        }
    }
}


// MARK: - Piano roll (melody or bass)

struct PianoRollView: View {
    @ObservedObject var engine: LockstepEngine
    let partID: String
    let rowH: CGFloat = 11

    private var notes: [MelodyNote] { engine.pattern.notes(partID) }

    var range: [Int] {
        let s = engine.settings
        let base = 12 * ((s.part(partID)?.octave ?? 4) + 1) + s.root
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
        let color = Theme.color(s.part(partID)?.kind ?? .melody)
        let kicks = Set((s.mainPart(.drums).map { p.hits($0.id) } ?? []).filter { $0.voice == .kick }.map { $0.step })
        let labels = pitches.map { n -> String in [0, 7].contains(((n - s.root) % 12 + 12) % 12) ? noteNames[n % 12] + "\(n / 12 - 1)" : "" }
        GridFrame(title: s.name(of: partID).uppercased(), color: color, active: !engine.playsAll && engine.sends(partID),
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
                engine.toggleNote(part: partID, step: step, pitch: UInt8(pitches[r]))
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
                if active { Text("this copy plays this").font(.system(size: 9)).foregroundColor(color) }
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
            .help("Drag into your DAW's timeline to drop every part as MIDI regions")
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
    let partID: String
    @State private var open = false
    @State private var newName = ""

    var body: some View {
        let s = engine.settings.part(partID) ?? Part(id: partID, kind: .drums, channel: 10)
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
                        ForEach(DrumMap.builtIn) { m in Button(m.name) { engine.applyDrumMap(part: partID, m) } }
                    }
                    if !engine.userDrumMaps.isEmpty {
                        Section("Yours") {
                            ForEach(engine.userDrumMaps) { m in Button(m.name) { engine.applyDrumMap(part: partID, m) } }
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
                            Button { engine.audition(v, part: partID) } label: {
                                Image(systemName: "speaker.wave.2.fill").font(.system(size: 11)).foregroundColor(Theme.drums)
                                    .frame(width: 24, height: 22)
                                    .background(RoundedRectangle(cornerRadius: 6).fill(Theme.drums.opacity(0.15)))
                            }
                            .buttonStyle(.plain)
                            .help("Hear \(v.short)")
                            Text(name(v)).font(.system(size: 12, weight: .semibold)).frame(width: 70, alignment: .leading)
                            Stepper(value: Binding(get: { n }, set: { engine.setDrumNote(part: partID, v, $0) }), in: 0...127) {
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
                    Button("Save map") { engine.saveDrumMap(named: newName, from: partID); newName = "" }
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
