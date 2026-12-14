import SwiftUI
#if os(macOS)
import AppKit
import UniformTypeIdentifiers
#endif

enum Theme {
    static let bg = Color(red: 0.055, green: 0.06, blue: 0.085)
    static let panel = Color(red: 0.10, green: 0.105, blue: 0.14)
    static let lane = Color(red: 0.075, green: 0.08, blue: 0.11)
    static let line = Color.white.opacity(0.07)
    static let text = Color(red: 0.93, green: 0.91, blue: 0.86)
    static let dim = Color.white.opacity(0.45)
    static let gold = Color(red: 0.86, green: 0.71, blue: 0.40)

    static func color(_ f: Family) -> Color {
        switch f {
        case .piano: return Color(red: 0.93, green: 0.86, blue: 0.70)
        case .strings: return Color(red: 0.86, green: 0.36, blue: 0.38)
        case .brass: return Color(red: 0.95, green: 0.62, blue: 0.24)
        case .winds: return Color(red: 0.36, green: 0.76, blue: 0.70)
        }
    }
    static func color(_ id: PartID) -> Color {
        let c = color(id.family)
        return id.isBass ? c.opacity(0.75) : c
    }
    static let serif = Font.system(size: 26, weight: .semibold, design: .serif)
}

/// The whole editor: piece controls, the section map and one lane per part. Used by the AU and the apps.
public struct OvertureView: View {
    @ObservedObject var engine: OvertureEngine
    var transport: AnyView?
    var onPartsChanged: (() -> Void)?

    public init(engine: OvertureEngine, transport: AnyView? = nil, onPartsChanged: (() -> Void)? = nil) {
        self.engine = engine
        self.transport = transport
        self.onPartsChanged = onPartsChanged
    }

    public var body: some View {
        VStack(spacing: 0) {
            header
            Divider().background(Theme.line)
            ScrollView {
                VStack(spacing: 14) {
                    PieceControls(engine: engine)
                    VStack(spacing: 6) {
                        SectionStrip(engine: engine)
                        ForEach(Family.allCases, id: \.self) { fam in
                            FamilyHeader(family: fam, included: engine.settings.ensemble.families.contains(fam))
                            ForEach(PartID.allCases.filter { $0.family == fam }) { id in
                                PartRow(engine: engine, id: id, onChannel: onPartsChanged)
                            }
                        }
                    }
                    .padding(12)
                    .background(RoundedRectangle(cornerRadius: 14).fill(Theme.panel))
                    Text("Each part plays on its own MIDI channel (and its own MIDI output in AUM / Loopy Pro). Point each channel at a different instrument. Lock keeps a part's notes; the dice gives that part a new take.")
                        .font(.caption).foregroundColor(Theme.dim)
                        .frame(maxWidth: .infinity, alignment: .leading)
                }
                .padding(12)
            }
        }
        .background(Theme.bg)
        .foregroundColor(Theme.text)
        .tint(Theme.gold)
        .preferredColorScheme(.dark)
    }

    private var header: some View {
        ViewThatFits(in: .horizontal) {
            HStack(spacing: 14) { titleBlock; Spacer(minLength: 8); headerButtons }
            VStack(alignment: .leading, spacing: 8) {
                HStack { titleBlock; Spacer(minLength: 8); ExportButton(engine: engine) }
                if let transport { transport }
            }
        }
        .padding(.horizontal, 14).padding(.vertical, 10)
    }

    private var titleBlock: some View {
        VStack(alignment: .leading, spacing: 2) {
            Text("Overture").font(Theme.serif).foregroundColor(Theme.gold)
            Text("\(engine.settings.style.title) · \(engine.settings.keyName) · \(engine.settings.beatsPerBar)/4 · \(engine.piece.bars) bars")
                .font(.system(size: 12, weight: .medium, design: .rounded)).foregroundColor(Theme.dim)
        }
        .fixedSize()
    }

    private var headerButtons: some View {
        HStack(spacing: 10) {
            if let transport { transport }
            ExportButton(engine: engine)
        }
        .fixedSize()
    }
}

// MARK: - Piece controls

struct PieceControls: View {
    @ObservedObject var engine: OvertureEngine

    private func bind<T>(_ kp: WritableKeyPath<Settings, T>, recompose: Bool = true) -> Binding<T> {
        Binding(get: { engine.settings[keyPath: kp] }, set: { v in engine.update(recompose: recompose) { $0[keyPath: kp] = v } })
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            LazyVGrid(columns: [GridItem(.adaptive(minimum: 150), spacing: 10, alignment: .leading)], alignment: .leading, spacing: 10) {
                Labeled("Style") {
                    Picker("", selection: bind(\.style)) { ForEach(Style.allCases) { Text($0.title).tag($0) } }
                }
                Labeled("Key") {
                    Picker("", selection: bind(\.tonic)) { ForEach(0..<12, id: \.self) { Text(noteNames[$0]).tag($0) } }
                }
                Labeled("Mode") {
                    Picker("", selection: bind(\.mode)) { ForEach(Mode.allCases) { Text($0.title).tag($0) } }
                }
                Labeled("Ensemble") {
                    Picker("", selection: bind(\.ensemble)) { ForEach(Ensemble.allCases) { Text($0.title).tag($0) } }
                }
                Labeled("Meter") {
                    Picker("", selection: bind(\.beatsPerBar)) { Text("3/4").tag(3); Text("4/4").tag(4) }.pickerStyle(.segmented)
                }
                Labeled("Phrase") {
                    Picker("", selection: bind(\.phraseBars)) { Text("4 bars").tag(4); Text("8 bars").tag(8) }.pickerStyle(.segmented)
                }
                Labeled("Sections: \(engine.settings.sectionCount)") {
                    Stepper("", value: bind(\.sectionCount), in: 2...8).labelsHidden()
                }
                Labeled("Complexity") {
                    Slider(value: bind(\.complexity), in: 0...1)
                }
                Labeled("Intensity") {
                    Slider(value: bind(\.intensity), in: 0...1)
                }
            }
            .pickerStyle(.menu)
            Text(engine.settings.style.blurb).font(.caption).foregroundColor(Theme.dim)
            ViewThatFits(in: .horizontal) {
                HStack(spacing: 8) { buttons }
                VStack(alignment: .leading, spacing: 8) {
                    HStack(spacing: 8) { newPiece; melody }
                    HStack(spacing: 8) { chords; orchestra }
                }
            }
        }
        .padding(12)
        .background(RoundedRectangle(cornerRadius: 14).fill(Theme.panel))
    }

    @ViewBuilder private var buttons: some View { newPiece; melody; chords; orchestra }
    private var newPiece: some View {
        Button { engine.newPiece() } label: { Label("New piece", systemImage: "sparkles") }
            .buttonStyle(Pill(color: Theme.gold, filled: true))
    }
    private var melody: some View {
        Button { engine.newMelody() } label: { Label("New melody", systemImage: "music.note") }.buttonStyle(Pill(color: Theme.gold))
    }
    private var chords: some View {
        Button { engine.newChords() } label: { Label("New chords", systemImage: "pianokeys") }.buttonStyle(Pill(color: Theme.gold))
    }
    private var orchestra: some View {
        Button { engine.newOrchestration() } label: { Label("Re-orchestrate", systemImage: "person.3.sequence.fill") }.buttonStyle(Pill(color: Theme.gold))
    }
}

struct Labeled<Content: View>: View {
    let title: String
    let content: Content
    init(_ title: String, @ViewBuilder content: () -> Content) { self.title = title; self.content = content() }
    var body: some View {
        VStack(alignment: .leading, spacing: 4) {
            Text(title.uppercased()).font(.system(size: 10, weight: .bold, design: .rounded)).foregroundColor(Theme.dim)
            content.labelsHidden().frame(maxWidth: .infinity, alignment: .leading)
        }
    }
}

// MARK: - Sections and lanes

let laneInset: CGFloat = 0

struct SectionStrip: View {
    @ObservedObject var engine: OvertureEngine
    var body: some View {
        Canvas { ctx, size in
            let p = engine.piece
            let L = max(1, p.lengthBeats)
            for sec in p.sections {
                let x0 = CGFloat(Double(sec.startBar * p.beatsPerBar) / L) * size.width
                let w = CGFloat(Double(sec.bars * p.beatsPerBar) / L) * size.width
                let r = CGRect(x: x0 + 1, y: 0, width: w - 2, height: size.height)
                ctx.fill(Path(roundedRect: r, cornerRadius: 6), with: .color(Theme.gold.opacity(0.08 + 0.07 * Double(sec.level))))
                let dyn = ["p", "mp", "f", "ff"][max(0, min(3, sec.level))]
                ctx.draw(Text(sec.letter).font(.system(size: 13, weight: .bold, design: .serif)).foregroundColor(Theme.gold),
                         at: CGPoint(x: x0 + 12, y: size.height / 2), anchor: .center)
                ctx.draw(Text(dyn).font(.system(size: 11, weight: .semibold, design: .serif).italic()).foregroundColor(Theme.dim),
                         at: CGPoint(x: x0 + w - 8, y: size.height / 2), anchor: .trailing)
            }
        }
        .frame(height: 24)
        .overlay(PlayheadOverlay(clock: engine.clock, length: engine.piece.lengthBeats))
    }
}

struct FamilyHeader: View {
    let family: Family
    let included: Bool
    var body: some View {
        HStack {
            Text(family.title.uppercased()).font(.system(size: 11, weight: .heavy, design: .rounded))
                .foregroundColor(Theme.color(family))
            if !included { Text("not in this ensemble").font(.caption2).foregroundColor(Theme.dim) }
            Spacer()
        }
        .padding(.top, 6)
    }
}

struct PartRow: View {
    @ObservedObject var engine: OvertureEngine
    let id: PartID
    var onChannel: (() -> Void)?

    var body: some View {
        let ps = engine.settings.part(id)
        let inEnsemble = engine.settings.ensemble.families.contains(id.family)
        VStack(alignment: .leading, spacing: 4) {
            ViewThatFits(in: .horizontal) {
                HStack(spacing: 6) { name; Spacer(minLength: 4); controls(ps) }
                VStack(alignment: .leading, spacing: 4) { name; controls(ps) }
            }
            Lane(engine: engine, id: id)
                .frame(height: 34)
                .opacity(engine.settings.audible(id) ? 1 : 0.35)
        }
        .opacity(inEnsemble ? 1 : 0.5)
    }

    private var name: some View {
        HStack(spacing: 6) {
            Circle().fill(Theme.color(id)).frame(width: 8, height: 8)
            Text(id.title).font(.system(size: 13, weight: .semibold, design: .rounded))
        }
        .fixedSize()
    }

    private func controls(_ ps: PartSettings) -> some View {
        HStack(spacing: 5) {
            Menu {
                ForEach(1...16, id: \.self) { ch in
                    Button("Channel \(ch)") { engine.updatePart(id) { $0.channel = ch }; onChannel?() }
                }
            } label: { Text("Ch \(ps.channel)").font(.system(size: 11, weight: .bold, design: .rounded)).monospacedDigit() }
            .menuStyle(.borderlessButton).fixedSize()
            .padding(.horizontal, 6).padding(.vertical, 3)
            .background(Capsule().stroke(Theme.line))

            Menu {
                ForEach([-2, -1, 0, 1, 2], id: \.self) { o in
                    Button(o == 0 ? "As written" : (o > 0 ? "+\(o) octave" : "\(o) octave")) { engine.updatePart(id) { $0.octave = o } }
                }
            } label: { Text(ps.octave == 0 ? "Oct" : (ps.octave > 0 ? "+\(ps.octave)" : "\(ps.octave)")).font(.system(size: 11, weight: .bold, design: .rounded)) }
            .menuStyle(.borderlessButton).fixedSize()
            .padding(.horizontal, 6).padding(.vertical, 3)
            .background(Capsule().stroke(Theme.line))

            Menu {
                ForEach(Dynamics.all, id: \.name) { d in
                    Button(d.name) { engine.updatePart(id) { $0.level = d.level } }
                }
            } label: {
                Text(Dynamics.name(for: ps.level)).font(.system(size: 12, weight: .semibold, design: .serif).italic()).frame(minWidth: 22)
            }
            .menuStyle(.borderlessButton).fixedSize()
            .padding(.horizontal, 6).padding(.vertical, 2)
            .background(Capsule().stroke(Theme.line))

            small("M", on: ps.muted, color: .red) { engine.updatePart(id) { $0.muted.toggle() } }
            small("S", on: ps.solo, color: .yellow) { engine.updatePart(id) { $0.solo.toggle() } }
            iconButton(ps.locked ? "lock.fill" : "lock.open", on: ps.locked) { engine.setLocked(id, !ps.locked) }
            iconButton("dice", on: false) { engine.reroll(id) }
        }
    }

    private func small(_ t: String, on: Bool, color: Color, _ action: @escaping () -> Void) -> some View {
        Button(action: action) {
            Text(t).font(.system(size: 11, weight: .heavy, design: .rounded)).frame(width: 22, height: 20)
                .background(RoundedRectangle(cornerRadius: 5).fill(on ? color.opacity(0.85) : Color.white.opacity(0.06)))
                .foregroundColor(on ? .black : Theme.text)
        }
        .buttonStyle(.plain)
    }

    private func iconButton(_ name: String, on: Bool, _ action: @escaping () -> Void) -> some View {
        Button(action: action) {
            Image(systemName: name).font(.system(size: 11, weight: .bold)).frame(width: 24, height: 20)
                .background(RoundedRectangle(cornerRadius: 5).fill(on ? Theme.gold.opacity(0.85) : Color.white.opacity(0.06)))
                .foregroundColor(on ? .black : Theme.text)
        }
        .buttonStyle(.plain)
    }
}

/// A mini piano roll of one part across the whole piece, with its role in each section.
struct Lane: View {
    @ObservedObject var engine: OvertureEngine
    let id: PartID
    var body: some View {
        let p = engine.piece
        let notes = p.notes[id] ?? []
        let roles = engine.roles(id)
        let color = Theme.color(id)
        Canvas { ctx, size in
            let L = max(1, p.lengthBeats)
            ctx.fill(Path(roundedRect: CGRect(origin: .zero, size: size), cornerRadius: 6), with: .color(Theme.lane))
            for (i, sec) in p.sections.enumerated() {
                let x0 = CGFloat(Double(sec.startBar * p.beatsPerBar) / L) * size.width
                if i > 0 { ctx.fill(Path(CGRect(x: x0, y: 0, width: 1, height: size.height)), with: .color(Theme.line)) }
                let role = i < roles.count ? roles[i] : .rest
                if role != .rest {
                    ctx.draw(Text(role.short).font(.system(size: 8, weight: .heavy, design: .rounded)).foregroundColor(color.opacity(0.55)),
                             at: CGPoint(x: x0 + 4, y: 2), anchor: .topLeading)
                }
            }
            guard !notes.isEmpty else { return }
            let lo = Double(notes.map { $0.pitch }.min()! - 1), hi = Double(notes.map { $0.pitch }.max()! + 1)
            let span = max(12, hi - lo)
            let top: CGFloat = 12, h = size.height - top - 3
            var path = Path()
            for n in notes {
                let x = CGFloat(n.start / L) * size.width
                let w = max(1.2, CGFloat(n.length / L) * size.width - 0.5)
                let y = top + h - CGFloat((Double(n.pitch) - lo) / span) * h
                path.addRect(CGRect(x: x, y: y - 1, width: w, height: 2))
            }
            ctx.fill(path, with: .color(color))
        }
        .overlay(PlayheadOverlay(clock: engine.clock, length: p.lengthBeats))
    }
}

struct PlayheadOverlay: View {
    @ObservedObject var clock: PlayheadClock
    let length: Double
    var body: some View {
        GeometryReader { g in
            if clock.beat >= 0 {
                Rectangle().fill(Theme.gold.opacity(0.85))
                    .frame(width: 1.5)
                    .offset(x: CGFloat(clock.beat / max(1, length)) * g.size.width)
            }
        }
        .allowsHitTesting(false)
    }
}

/// Part level shown as a dynamic marking.
enum Dynamics {
    static let all: [(name: String, level: Double)] = [("pp", 0.18), ("p", 0.3), ("mp", 0.42), ("mf", 0.5), ("f", 0.64), ("ff", 0.82)]
    static func name(for level: Double) -> String {
        all.min(by: { abs($0.level - level) < abs($1.level - level) })?.name ?? "mf"
    }
}

// MARK: - Buttons

struct Pill: ButtonStyle {
    let color: Color
    var filled = false
    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .font(.system(size: 12, weight: .semibold, design: .rounded))
            .padding(.horizontal, 12).padding(.vertical, 7)
            .background(Capsule().fill(filled ? color : color.opacity(0.12)))
            .overlay(Capsule().stroke(color.opacity(filled ? 0 : 0.5)))
            .foregroundColor(filled ? .black : color)
            .opacity(configuration.isPressed ? 0.7 : 1)
    }
}

struct ExportButton: View {
    @ObservedObject var engine: OvertureEngine
    #if os(iOS)
    @State private var url: URL?
    #endif

    var body: some View {
        #if os(macOS)
        HStack(spacing: 8) {
            Label("Drag MIDI", systemImage: "hand.draw")
                .font(.system(size: 12, weight: .semibold, design: .rounded))
                .padding(.horizontal, 12).padding(.vertical, 7)
                .background(Capsule().fill(Color.white.opacity(0.08)))
                .onDrag {
                    if let url = engine.exportMIDI(), let p = NSItemProvider(contentsOf: url) { return p }
                    return NSItemProvider()
                }
                .help("Drag into your DAW to drop every part as its own MIDI track")
            if engine.standalone {
                Button { save() } label: { Label("Save MIDI…", systemImage: "square.and.arrow.down") }
                    .buttonStyle(Pill(color: .white))
            }
        }
        #else
        ZStack {
            Color.clear.frame(width: 1, height: 1)
            if let url {
                ShareLink(item: url) { Label("MIDI", systemImage: "square.and.arrow.up") }
                    .buttonStyle(Pill(color: .white))
            }
        }
        .task(id: engine.revision) { url = engine.exportMIDI() }
        #endif
    }

    #if os(macOS)
    private func save() {
        guard let src = engine.exportMIDI() else { return }
        let panel = NSSavePanel()
        panel.nameFieldStringValue = src.lastPathComponent
        if let t = UTType(filenameExtension: "mid") { panel.allowedContentTypes = [t] }
        if panel.runModal() == .OK, let dst = panel.url {
            try? FileManager.default.removeItem(at: dst)
            try? FileManager.default.copyItem(at: src, to: dst)
        }
    }
    #endif
}
