import SwiftUI

// The "Studio" look: the collaborator's design (DrumBridge Collab › Assets, 2026-11-19).
// Fixed 960 x 560 pt canvas, scaled to fit the plug-in window. Art lives in StudioArt.xcassets.
// Panel, brain, bezel, ticks, inner ring, pads and OPT pills were redrawn by Claude to match the render
// (generator: Claude Workbench/scripts/drumbridge/studio_art_gen.py). Swap any PNG to restyle; no code change.
// Studio v2 (2026-11-22): art from ElevenLabs renders, look "C" (scripts/drumbridge/studio_art_gen_v2.py).
// Brains (2026-11-23, Evan): the page is only the brain in its ring, the Settings gear and the pads, floating
// in space (SpaceBackground, drawn in code). Under the brain: MIDI MAP dropdown, CHANNEL dropdown, and the
// brain row (1 2 3 … +). Every brain translates at the same time on its own channel; the pads and both
// dropdowns show the selected brain.

// MARK: - Palette (DrumBridge_Art_Spec.md)

extension Color {
    init(hex: UInt32, alpha: Double = 1) {
        self.init(.sRGB, red: Double((hex >> 16) & 0xFF) / 255, green: Double((hex >> 8) & 0xFF) / 255,
                  blue: Double(hex & 0xFF) / 255, opacity: alpha)
    }
}

enum StudioColor {
    static let text = Color(hex: 0xF1F5F9)
    static let muted = Color(hex: 0x94A3B8)
    static let slate = Color(hex: 0x475569)
    static let cyan = Color(hex: 0x22D3EE)
    static let violet = Color(hex: 0xA855F7)
    static let magenta = Color(hex: 0xEC4899)
    static let amber = Color(hex: 0xF59E0B)
    static let green = Color(hex: 0x10B981)
    static let chassis = Color(hex: 0x161920)
    static let border = Color(hex: 0x363D4B)
}

extension Articulation {
    /// Family colour strip on the pads.
    var studioColor: Color {
        switch group {
        case .kick: return StudioColor.cyan
        case .snare: return StudioColor.magenta
        case .hihat: return StudioColor.amber
        case .toms: return StudioColor.violet
        case .cymbals: return StudioColor.green
        case .percussion: return StudioColor.cyan
        }
    }

    /// Short pad name, as in the collab brief.
    var studioName: String {
        switch self {
        case .hihatClosed: return "Closed hat"
        case .hihatHalf: return "Half hat"
        case .hihatOpen: return "Open hat"
        case .hihatPedal: return "Hat pedal"
        case .snareRimshot: return "Rimshot"
        case .tom1: return "Tom 1"
        case .tom3: return "Tom 2"
        case .tom5: return "Floor tom"
        case .tom6: return "Floor tom 2"
        case .crash1: return "Crash"
        default: return name
        }
    }
}

// MARK: - Studio view

struct StudioView: View {
    @ObservedObject var engine: DrumBridgeEngine

    /// The 16 pads, 01 top left → 16 bottom right. Same as the auto-learn order (KeyLab pads 36–51).
    static let defaultPads: [Articulation] = [.kick, .snare, .hihatClosed, .hihatOpen,
                                              .tom1, .tom3, .tom5, .crash1,
                                              .ride, .rideBell, .snareRimshot, .sideStick,
                                              .clap, .hihatPedal, .crash2, .china]
    @AppStorage("DrumBridge.studioPads") private var padsRaw = StudioView.defaultPads.map(\.rawValue).joined(separator: ",")

    @State private var armed = false
    @State private var drawer = false
    @State private var showPresets = false
    @State private var showChannels = false
    @State private var showOutChannels = false
    @State private var pulse: CGFloat = 1
    @State private var gotIt = false
    @State private var flashPad: Int?

    static let W: CGFloat = 960, H: CGFloat = 560

    private var pads: [Articulation] {
        let a = padsRaw.split(separator: ",").compactMap { Articulation(rawValue: String($0)) }
        return a.count == 16 ? a : Self.defaultPads
    }

    var body: some View {
        GeometryReader { geo in
            let s = min(geo.size.width / Self.W, geo.size.height / Self.H)
            scene
                .frame(width: Self.W, height: Self.H)
                .scaleEffect(s)
                .frame(width: geo.size.width, height: geo.size.height)
        }
        .background(SpaceBackground())
        .environment(\.colorScheme, .dark)
        .onChange(of: engine.beatTick) { _ in beat() }
        .onChange(of: engine.learnCount) { _ in
            gotIt = true
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.35) { gotIt = false }
        }
        .onChange(of: engine.learnTarget) { t in if t != nil { armed = false } }
        .onChange(of: engine.monitor.first?.id) { _ in hitFromMonitor() }
    }

    private var scene: some View {
        ZStack(alignment: .topLeading) {
            topBar.frame(width: Self.W, height: 64)

            brainHub.position(x: 226, y: 286)
            padGrid.frame(width: 484, height: 452).offset(x: 452, y: 72)

            if drawer {
                editorDrawer
                    .frame(width: 495, height: Self.H - 64)
                    .offset(x: Self.W - 495, y: 64)
                    .transition(.move(edge: .trailing))
            }
        }
        .frame(width: Self.W, height: Self.H, alignment: .topLeading)
        .clipped()
    }

    // MARK: Top bar

    private var topBar: some View {
        HStack(spacing: 0) {
            // DB logo (ElevenLabs art, 2026-11-25), top-left over the space background.
            Image("studio_db_logo").resizable().frame(width: 84, height: 58)
                .padding(.leading, 22).padding(.top, 2)
                .help("DrumBridge")
            Spacer(minLength: 0)

            // Only the Settings gear for now (2026-11-22, Evan). To add a button later, add another
            // optSlot(on:enabled:label:) here: same pill art (studio_opt_button_*), same 68x30 size.
            HStack(spacing: 8) {
                optSlot(on: drawer, enabled: true, label: nil) { withAnimation(.easeOut(duration: 0.22)) { drawer.toggle() } }
                    .help("Settings")
            }
            .frame(width: 300, alignment: .trailing)
            .padding(.trailing, 24)
        }
    }

    /// IN and OUT dropdowns side by side under the map dropdown (2026-11-27, Evan: separate menus).
    /// IN = the channel the selected brain listens on; OUT = the channel it sends on.
    private var channelDropdown: some View {
        let b = engine.config.brain
        return HStack(spacing: 8) {
            channelBox("IN", value: b.channel.map { "\($0)" } ?? "All", open: $showChannels,
                       tip: "The MIDI channel this brain listens on. All = every channel no other brain has.") {
                StudioChannelMenu(engine: engine, mode: .input) { showChannels = false }
            }
            channelBox("OUT", value: b.outChannel.map { "\($0)" } ?? "Same", open: $showOutChannels,
                       tip: "The MIDI channel this brain sends on. Same = the IN channel.") {
                StudioChannelMenu(engine: engine, mode: .output) { showOutChannels = false }
            }
        }
        .frame(width: 300, height: 34)
    }

    private func channelBox<Content: View>(_ label: String, value: String, open: Binding<Bool>, tip: String,
                                        @ViewBuilder menu: @escaping () -> Content) -> some View {
        Button { open.wrappedValue.toggle() } label: {
            ZStack {
                Image("studio_preset_menu_box").resizable().frame(width: 146, height: 34)
                HStack(spacing: 8) {
                    Text(label).font(.system(size: 9, weight: .bold)).tracking(0.8)
                        .foregroundColor(StudioColor.cyan)
                    Text(value)
                        .font(.system(size: 12.5, weight: .medium))
                        .foregroundColor(StudioColor.text)
                    Spacer(minLength: 4)
                    Image(systemName: open.wrappedValue ? "chevron.up" : "chevron.down")
                        .font(.system(size: 11, weight: .bold))
                        .foregroundColor(StudioColor.cyan)
                }
                .padding(.horizontal, 12)
                .frame(width: 146, height: 34)
            }
        }
        .buttonStyle(.plain)
        .help(tip)
        .popover(isPresented: open, arrowEdge: .bottom) { menu() }
    }

    /// Brain row: one chip per brain (click = show that brain on the pads), then + to add another.
    private var brainRow: some View {
        HStack(spacing: 8) {
            ForEach(Array(engine.config.brains.enumerated()), id: \.element.id) { i, b in
                brainChip("\(i + 1)", on: i == engine.config.brainIndex) { engine.selectBrain(i) }
                    .help(brainTip(i, b))
                    .contextMenu {
                        Button("Remove brain \(i + 1)") { engine.removeBrain(i) }
                            .disabled(engine.config.brains.count < 2)
                    }
            }
            if engine.canAddBrain {
                brainChip("+", on: false) { engine.addBrain() }
                    .help("Add another brain with its own MIDI map. It starts on IN All (plays when selected); give it its own IN channel to play alongside the others.")
            }
        }
        .frame(width: 300, height: 30)
    }

    private func brainTip(_ i: Int, _ b: Brain) -> String {
        let map = shortDevice(engine.config.device(of: b).name) + " → " + engine.config.plugin(of: b).name
        let inCh = b.channel.map(String.init) ?? "All"
        let outCh = b.outChannel.map(String.init) ?? "same"
        return "Brain \(i + 1): \(map), in \(inCh), out \(outCh). Right-click to remove."
    }

    private func brainChip(_ text: String, on: Bool, action: @escaping () -> Void) -> some View {
        Button(action: action) {
            Text(text)
                .font(.system(size: 13, weight: .bold, design: .rounded))
                .foregroundColor(on ? StudioColor.text : StudioColor.muted)
                .frame(width: 30, height: 30)
                .background(Circle().fill(on ? StudioColor.cyan.opacity(0.24) : Color.black.opacity(0.45)))
                .overlay(Circle().stroke(on ? StudioColor.cyan.opacity(0.9) : StudioColor.border, lineWidth: 1))
                .shadow(color: on ? StudioColor.cyan.opacity(0.55) : .clear, radius: 5)
                .contentShape(Circle())
        }
        .buttonStyle(.plain)
    }

    /// MIDI map dropdown under the brain (replaced the hi-hat meter, 2026-11-22).
    private var mapDropdown: some View {
        Button { showPresets.toggle() } label: {
            ZStack {
                Image("studio_preset_menu_box").resizable().frame(width: 300, height: 40)
                HStack(spacing: 8) {
                    VStack(alignment: .leading, spacing: 1) {
                        Text("MIDI MAP").font(.system(size: 9, weight: .bold)).tracking(0.8)
                            .foregroundColor(StudioColor.cyan)
                        Text("\(shortDevice(engine.device.name)) → \(engine.plugin.name)")
                            .font(.system(size: 12.5, weight: .medium))
                            .foregroundColor(StudioColor.text)
                    }
                    .lineLimit(1).truncationMode(.middle)
                    Spacer(minLength: 8)
                    Image(systemName: showPresets ? "chevron.up" : "chevron.down")
                        .font(.system(size: 11, weight: .bold))
                        .foregroundColor(StudioColor.cyan)
                }
                .padding(.horizontal, 14)
                .frame(width: 300, height: 40)
            }
        }
        .buttonStyle(.plain)
        .help("Pick a MIDI map: your controller and the drum plugin it plays")
        .popover(isPresented: $showPresets, arrowEdge: .bottom) {
            StudioMapMenu(engine: engine, openEditor: { drawer = true }) { showPresets = false }
        }
    }

    /// One reusable OPT slot. `label == nil` = the Settings gear.
    private func optSlot(on: Bool, enabled: Bool, label: String?, action: @escaping () -> Void) -> some View {
        Button(action: action) {
            ZStack {
                Image(!enabled ? "studio_opt_button_disabled" : (on ? "studio_opt_button_on" : "studio_opt_button_off"))
                    .resizable().frame(width: 68, height: 30)
                if let label {
                    Text(label)
                        .font(.system(size: 11, weight: .bold))
                        .tracking(11 * 0.05)
                        .foregroundColor(!enabled ? StudioColor.slate : (on ? StudioColor.text : StudioColor.muted))
                } else {
                    Image(on ? "studio_settings_gear_active" : "studio_settings_gear_idle")
                        .resizable().frame(width: 22, height: 22)
                        .shadow(color: on ? StudioColor.cyan.opacity(0.7) : .clear, radius: 5)
                }
            }
        }
        .buttonStyle(.plain)
        .disabled(!enabled)
    }

    // MARK: Brain hub

    private var brainBusy: Bool { armed || engine.learnTarget != nil || engine.autoLearn }

    private var litTicks: Int {
        let total = 60
        if engine.autoLearn, !engine.autoQueue.isEmpty {
            return Int((Double(engine.autoIndex) / Double(engine.autoQueue.count) * Double(total)).rounded())
        }
        return armed || engine.learnTarget != nil ? total : 0
    }

    private var brainHub: some View {
        let busy = brainBusy
        let lit = litTicks
        return VStack(spacing: 8) {
            ZStack {
                // Chrome bezel removed 2026-11-25 (Evan): the brain floats in space with only its LED ticks.
                ForEach(0..<60, id: \.self) { i in
                    Image(i < lit ? "studio_led_tick_lit" : "studio_led_tick_unlit")
                        .resizable().frame(width: 9, height: 22)
                        .offset(y: -123)
                        .rotationEffect(.degrees(Double(i) * 6))
                }
                Image("studio_inner_ring_glow").resizable().frame(width: 216, height: 216)
                    .opacity(busy ? 1 : 0.45)
                ZStack {
                    Image("studio_brain_glow").resizable().frame(width: 190, height: 190)
                        .opacity(gotIt ? 1 : (engine.autoLearn ? Double(0.35 + (pulse - 1) * 10) : (busy ? 0.85 : 0.3)))
                        .scaleEffect(gotIt ? 1.12 : 1)
                    Image("studio_brain_base").resizable().frame(width: 190, height: 190)
                }
                .scaleEffect(engine.autoLearn ? pulse : (busy ? 1.03 : 1))
                .brightness(gotIt ? 0.25 : 0)
            }
            .frame(width: 320, height: 320)
            .contentShape(Circle())
            .onTapGesture(count: 2) {
                if engine.autoLearn { engine.stopAutoLearn() } else { armed = false; startAuto() }
            }
            .onTapGesture {
                if engine.autoLearn { engine.stopAutoLearn() }
                else if armed || engine.learnTarget != nil { armed = false; engine.learnTarget = nil }
                else { armed = true }
            }
            .help("Click: learn one sound (then click a pad and hit your controller pad). Double-click: auto-learn the whole kit in time. Click again to stop.")

            statusLine.frame(height: 14).opacity(busy ? 1 : 0)
            mapDropdown
            channelDropdown
            brainRow
        }
        .frame(width: 420)
    }

    private var statusLine: some View {
        HStack(spacing: 8) {
            if let hint = engine.learnHint {
                Text(hint)
            } else if engine.autoLearn, let a = engine.autoTarget {
                Text("Auto-learn \(engine.autoIndex + 1)/\(engine.autoQueue.count) • Hit the pad for \(a.studioName)")
                Button("Skip") { engine.skipAutoLearn() }.buttonStyle(.borderless).foregroundColor(StudioColor.cyan)
            } else if let a = engine.learnTarget {
                Text("Hit a controller pad for \(a.studioName) • click the brain to cancel")
            } else if armed {
                Text("Learn armed • click a pad, then hit your controller")
            } else {
                Text(" ")
            }
        }
        .font(.system(size: 11, weight: .semibold))
        .foregroundColor(busyColor)
        .lineLimit(1)
    }

    private var busyColor: Color { brainBusy ? StudioColor.cyan : StudioColor.muted }

    // MARK: Pads

    private var padGrid: some View {
        let cols = Array(repeating: GridItem(.fixed(112), spacing: 12), count: 4)
        return LazyVGrid(columns: cols, spacing: 12) {
            ForEach(Array(pads.enumerated()), id: \.offset) { i, a in pad(i, a) }
        }
    }

    private enum PadStatus { case exact, substituted, none }

    private func status(_ a: Articulation, mapped: Bool) -> PadStatus {
        guard mapped, let r = Compiler.resolve(a, in: engine.plugin) else { return .none }
        return r.via == a ? .exact : .substituted
    }

    private func pad(_ i: Int, _ a: Articulation) -> some View {
        let input = inputLabel(for: a)
        let st = status(a, mapped: input != nil)
        let hit = flashPad == i
        let selected = engine.learnTarget == a
        let learning = engine.autoTarget == a
        let dot: Color = st == .exact ? StudioColor.green : (st == .substituted ? StudioColor.amber : StudioColor.slate)
        return ZStack(alignment: .topLeading) {
            Image(hit ? "studio_pad_pressed" : "studio_pad_up").resizable().frame(width: 112, height: 104)
            VStack(spacing: 0) {
                Image("studio_pad_color_strip_white").resizable().renderingMode(.template)
                    .foregroundColor(a.studioColor)
                    .frame(width: 92, height: 6)
                    .shadow(color: a.studioColor.opacity(hit ? 0.95 : 0.55), radius: hit ? 7 : 4)
                    .padding(.top, 8)
                Spacer(minLength: 0)
                Text(String(format: "%02d", i + 1)).font(.system(size: 20, weight: .bold)).foregroundColor(StudioColor.text)
                    .shadow(color: .black.opacity(0.5), radius: 1, y: 1)
                Text(a.studioName).font(.system(size: 11, weight: .semibold))
                    .foregroundColor(input == nil ? StudioColor.slate : Color(hex: 0xCBD5E1))
                    .lineLimit(1).minimumScaleFactor(0.7)
                    .padding(.top, 2)
                Spacer(minLength: 0)
                HStack {
                    Text(input ?? "— Unmapped")
                        .font(.system(size: 8.5, design: .monospaced))
                        .italic(input == nil)
                        .foregroundColor(input == nil ? StudioColor.slate : Color(hex: 0x64748B))
                        .lineLimit(1).minimumScaleFactor(0.7)
                    Spacer(minLength: 2)
                    Circle().fill(dot).frame(width: 7, height: 7)
                        .shadow(color: st == .none ? .clear : dot.opacity(0.7), radius: 3)
                }
                .padding(.bottom, 9)
            }
            .padding(.horizontal, 10)
            .frame(width: 112, height: 104)

            if selected || learning {
                Image("studio_pad_selected_outline").resizable().frame(width: 118, height: 110)
                    .offset(x: -3, y: -3)
                    .opacity(learning ? Double(0.55 + (pulse - 1) * 7) : 1)
            }
        }
        .frame(width: 112, height: 104)
        .scaleEffect(hit ? 0.96 : 1)
        .opacity(input == nil ? 0.48 : 1)
        .contentShape(Rectangle())
        .onTapGesture { tapPad(i, a) }
        .contextMenu { padMenu(i, a) }
        .help("\(a.name): click to hear it. With the brain lit, click it and then hit your controller pad. Right-click for more.")
    }

    @ViewBuilder private func padMenu(_ i: Int, _ a: Articulation) -> some View {
        Button("Learn this pad") { engine.learnTarget = a }
        if let r = Compiler.resolve(a, in: engine.plugin) {
            Button("Play it (\(shortNoteName(r.note)))") { engine.audition(note: r.note) }
        }
        Button("Forget its controller pads") { engine.clearPads(for: a) }
        Divider()
        Menu("Change sound") {
            ForEach(Articulation.Group.allCases, id: \.self) { g in
                Menu(g.rawValue) {
                    ForEach(Articulation.allCases.filter { $0.group == g }) { s in
                        Button(s.name) { setPad(i, s) }
                    }
                }
            }
        }
        Button("Reset all pads") { padsRaw = Self.defaultPads.map(\.rawValue).joined(separator: ",") }
    }

    private func setPad(_ i: Int, _ a: Articulation) {
        var p = pads
        p[i] = a
        padsRaw = p.map(\.rawValue).joined(separator: ",")
    }

    private func tapPad(_ i: Int, _ a: Articulation) {
        if armed || engine.learnTarget != nil {
            engine.learnTarget = a
            armed = false
        } else if engine.autoLearn {
            engine.jumpAutoLearn(to: a)
        } else if let r = Compiler.resolve(a, in: engine.plugin) {
            engine.audition(note: r.note)
        }
        flash(i)
    }

    private func startAuto() {
        let rest = DrumBridgeEngine.kitOrder.filter { !pads.contains($0) }
        engine.startAutoLearn(order: pads + rest)
    }

    // MARK: Settings drawer (the gear)
    // Simple, themed settings (2026-11-22). The old editor tabs (Map, Plugin, Monitor, Profiles)
    // sit behind "Advanced" so nothing is lost.

    @AppStorage("DrumBridge.look") private var look = "studio"
    @State private var tab: DrumBridgeView.EditorTab = .map
    @State private var advanced = false
    @State private var savedNote = false

    private var editorDrawer: some View {
        VStack(spacing: 0) {
            HStack(spacing: 8) {
                if advanced {
                    Button { advanced = false } label: {
                        Image(systemName: "chevron.left").foregroundColor(StudioColor.cyan)
                    }
                    .buttonStyle(.borderless).help("Back to Settings")
                }
                Image("studio_settings_gear_active").resizable().frame(width: 18, height: 18)
                Text(advanced ? "Advanced" : "Settings").font(.system(size: 14, weight: .bold)).foregroundColor(StudioColor.text)
                Spacer()
                Button { withAnimation(.easeOut(duration: 0.22)) { drawer = false; advanced = false } } label: {
                    Image(systemName: "xmark").foregroundColor(StudioColor.muted)
                }
                .buttonStyle(.borderless)
            }
            .padding(.horizontal, 16).padding(.vertical, 12)
            Rectangle().fill(StudioColor.border).frame(height: 1)

            if advanced { advancedPanel } else { simpleSettings }
        }
        .background(StudioColor.chassis.opacity(0.98))
        .overlay(Rectangle().fill(StudioColor.border).frame(width: 1), alignment: .leading)
        .shadow(color: .black.opacity(0.6), radius: 18, x: -6)
    }

    private var simpleSettings: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 14) {
                studioSection("FEEL") {
                    HStack(spacing: 10) {
                        Text("Softer").studioCaption()
                        Slider(value: $engine.config.settings.velocityCurve, in: -1...1).tint(StudioColor.cyan)
                        Text("Louder").studioCaption()
                    }
                    HStack {
                        Text("Minimum velocity").studioLabel()
                        Spacer()
                        stepButton("minus") { engine.config.settings.minVelocity = max(1, engine.config.settings.minVelocity - 1) }
                        Text("\(engine.config.settings.minVelocity)")
                            .font(.system(size: 13, weight: .semibold, design: .monospaced))
                            .foregroundColor(StudioColor.cyan).frame(width: 34)
                        stepButton("plus") { engine.config.settings.minVelocity = min(127, engine.config.settings.minVelocity + 1) }
                    }
                }

                studioSection("MIDI") {
                    Text("Each brain has its own IN and OUT under the brain. Listen and Send here only apply to a brain set to All / Same.")
                        .studioCaption().fixedSize(horizontal: false, vertical: true)
                    HStack {
                        Text("Listen on channel").studioLabel()
                        Spacer()
                        studioMenu(engine.config.settings.inputChannel.map(String.init) ?? "All") {
                            Button("All") { engine.config.settings.inputChannel = nil }
                            ForEach(1...16, id: \.self) { n in Button("\(n)") { engine.config.settings.inputChannel = n } }
                        }
                    }
                    HStack {
                        Text("Send on channel").studioLabel()
                        Spacer()
                        studioMenu(engine.config.settings.outputChannel.map(String.init) ?? "Keep") {
                            Button("Keep") { engine.config.settings.outputChannel = nil }
                            ForEach(1...16, id: \.self) { n in Button("\(n)") { engine.config.settings.outputChannel = n } }
                        }
                    }
                    HStack {
                        Text("Pass notes the map doesn't list").studioLabel()
                        Spacer()
                        Toggle("", isOn: $engine.config.settings.passUnmapped)
                            .labelsHidden().toggleStyle(.switch).tint(StudioColor.cyan).controlSize(.small)
                    }
                    HStack {
                        Text("Learn follows my pads").studioLabel()
                        Spacer()
                        Toggle("", isOn: $engine.config.settings.learnFollowsPads)
                            .labelsHidden().toggleStyle(.switch).tint(StudioColor.cyan).controlSize(.small)
                    }
                    .help("On: when learning, a pad on a channel this brain doesn't hear is still learned, and the brain's IN switches to that channel. Off: only pads on the brain's IN channel are learned.")
                }

                studioSection("LOOK") {
                    HStack(spacing: 8) {
                        studioPill("Studio", on: look != "bridge") { look = "studio" }
                        studioPill("Bridge", on: look == "bridge") { look = "bridge" }
                        Spacer()
                    }
                }

                HStack(spacing: 8) {
                    studioPill(savedNote ? "Saved ✓" : "Save as default", on: savedNote) {
                        engine.saveAsDefault()
                        savedNote = true
                        DispatchQueue.main.asyncAfter(deadline: .now() + 1.5) { savedNote = false }
                    }
                    .help("New DrumBridge instances start with these settings and this map")
                    Spacer()
                    studioPill("Advanced ›", on: false) { advanced = true }
                        .help("Edit maps note by note, plugin notes, MIDI monitor, profiles")
                }
            }
            .padding(16)
        }
    }

    private var advancedPanel: some View {
        VStack(spacing: 0) {
            HStack(spacing: 8) {
                studioPill("Map", on: tab == .map) { tab = .map }
                studioPill("Plugin", on: tab == .plugin) { tab = .plugin }
                studioPill("Monitor", on: tab == .monitor) { tab = .monitor }
                studioPill("Profiles", on: tab == .settings) { tab = .settings }
                Spacer()
            }
            .padding(.horizontal, 16).padding(.vertical, 10)
            Group {
                switch tab {
                case .map: MapTab(engine: engine)
                case .plugin: PluginTab(engine: engine)
                case .settings: SettingsTab(engine: engine, showBasics: false)
                case .monitor: MonitorTab(engine: engine)
                }
            }
            .frame(maxWidth: .infinity, maxHeight: .infinity)
        }
    }

    // Themed building blocks: reuse these for any new setting or button.

    private func studioSection<Content: View>(_ title: String, @ViewBuilder _ content: () -> Content) -> some View {
        VStack(alignment: .leading, spacing: 10) {
            Text(title).font(.system(size: 10, weight: .bold)).tracking(0.8).foregroundColor(StudioColor.muted)
            VStack(alignment: .leading, spacing: 10) { content() }
                .padding(12)
                .background(RoundedRectangle(cornerRadius: 10).fill(Color.white.opacity(0.04)))
                .overlay(RoundedRectangle(cornerRadius: 10).stroke(StudioColor.border, lineWidth: 1))
        }
    }

    private func studioPill(_ text: String, on: Bool, action: @escaping () -> Void) -> some View {
        Button(action: action) {
            Text(text)
                .font(.system(size: 11, weight: .bold)).tracking(0.4)
                .foregroundColor(on ? StudioColor.text : StudioColor.muted)
                .padding(.horizontal, 12).padding(.vertical, 6)
                .background(Capsule().fill(on ? StudioColor.cyan.opacity(0.22) : Color.white.opacity(0.05)))
                .overlay(Capsule().stroke(on ? StudioColor.cyan.opacity(0.8) : StudioColor.border, lineWidth: 1))
                .shadow(color: on ? StudioColor.cyan.opacity(0.45) : .clear, radius: 4)
        }
        .buttonStyle(.plain)
    }

    private func studioMenu<Content: View>(_ value: String, @ViewBuilder _ items: () -> Content) -> some View {
        Menu { items() } label: {
            Text(value).font(.system(size: 12, weight: .semibold, design: .monospaced))
        }
        .menuStyle(.borderlessButton)
        .fixedSize()
        .tint(StudioColor.cyan)
        .padding(.horizontal, 10).padding(.vertical, 4)
        .background(Capsule().fill(Color.white.opacity(0.05)))
        .overlay(Capsule().stroke(StudioColor.border, lineWidth: 1))
    }

    private func stepButton(_ icon: String, action: @escaping () -> Void) -> some View {
        Button(action: action) {
            Image(systemName: icon).font(.system(size: 10, weight: .bold))
                .foregroundColor(StudioColor.cyan)
                .frame(width: 22, height: 22)
                .background(Circle().fill(Color.white.opacity(0.05)))
                .overlay(Circle().stroke(StudioColor.border, lineWidth: 1))
        }
        .buttonStyle(.plain)
    }

    // MARK: Helpers

    /// "Pad 3 / D1" for a controller pad, or just the note for keys and kits.
    private func inputLabel(for a: Articulation) -> String? {
        let mine = engine.device.entries.filter { $0.articulation == a }
        guard let e = mine.first(where: { $0.channel != nil }) ?? mine.first else { return nil }
        return padName(e) ?? (shortNoteName(e.note) + (mine.count > 1 ? " +\(mine.count - 1)" : ""))
    }

    private func padName(_ e: DeviceEntry) -> String? {
        guard let l = e.label, l.hasPrefix("Pad "),
              let n = Int(l.dropFirst(4).prefix(while: { $0.isNumber })) else { return nil }
        return "Pad \(l.contains("Bank B") ? n + 8 : n) / \(shortNoteName(e.note))"
    }

    private func shortDevice(_ name: String) -> String {
        name.replacingOccurrences(of: "Arturia ", with: "").replacingOccurrences(of: "KeyLab Essential", with: "KeyLab")
            .replacingOccurrences(of: " mkII", with: "")
    }

    private func flash(_ i: Int) {
        flashPad = i
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.12) { if flashPad == i { flashPad = nil } }
    }

    private func hitFromMonitor() {
        guard let e = engine.monitor.first, e.kind != 1, let out = e.outNote else { return }
        // Only the selected brain's hits light the pads (auditions always do).
        guard e.kind == 2 || engine.selectedBrainOwns(channel: e.inChannel) else { return }
        if let i = pads.firstIndex(where: { Compiler.resolve($0, in: engine.plugin)?.note == out }) { flash(i) }
    }

    private func beat() {
        pulse = engine.beatInBar == 0 ? 1.08 : 1.06
        DispatchQueue.main.async {
            withAnimation(.timingCurve(0.16, 1, 0.3, 1, duration: 0.4)) { pulse = 1 }
        }
    }
}

private extension Text {
    func studioLabel() -> some View { self.font(.system(size: 12, weight: .medium)).foregroundColor(StudioColor.text) }
    func studioCaption() -> some View { self.font(.system(size: 10.5)).foregroundColor(StudioColor.muted) }
}

// MARK: - Space background

/// Deep-space backdrop drawn in code (no art file): dark gradient, soft nebula clouds, a fixed star field.
struct SpaceBackground: View {
    // 2026-11-25: ElevenLabs nebula art (studio_space_background) sits over the code-drawn sky,
    // which stays underneath as a fallback.
    var body: some View {
        ZStack {
            codeSky
            Color.clear.overlay(Image("studio_space_background").resizable().scaledToFill())
        }
        .clipped()
    }

    private var codeSky: some View {
        Canvas { ctx, size in
            let w = size.width, h = size.height, m = max(w, h)
            ctx.fill(Path(CGRect(origin: .zero, size: size)),
                     with: .linearGradient(Gradient(colors: [Color(hex: 0x070A1C), Color(hex: 0x03040B), Color(hex: 0x0A0618)]),
                                           startPoint: .zero, endPoint: CGPoint(x: w, y: h)))

            // Nebula clouds: x, y, radius (fractions of the window), colour, strength.
            let clouds: [(CGFloat, CGFloat, CGFloat, Color, Double)] = [
                (0.22, 0.50, 0.42, StudioColor.violet, 0.30),
                (0.10, 0.18, 0.30, StudioColor.cyan, 0.16),
                (0.72, 0.30, 0.38, Color(hex: 0x3B5BDB), 0.20),
                (0.90, 0.88, 0.34, StudioColor.magenta, 0.15),
                (0.48, 0.96, 0.30, StudioColor.cyan, 0.10),
            ]
            for c in clouds {
                let p = CGPoint(x: c.0 * w, y: c.1 * h), r = c.2 * m
                ctx.fill(Path(ellipseIn: CGRect(x: p.x - r, y: p.y - r, width: 2 * r, height: 2 * r)),
                         with: .radialGradient(Gradient(colors: [c.3.opacity(c.4), c.3.opacity(c.4 * 0.35), c.3.opacity(0)]),
                                               center: p, startRadius: 0, endRadius: r))
            }

            // Stars: same every time (fixed seed), so the sky doesn't jump when the window redraws.
            var seed: UInt64 = 0x9E3779B97F4A7C15
            let tints: [Color] = [.white, .white, .white, Color(hex: 0xBFE9FF), Color(hex: 0xE3D4FF), Color(hex: 0xFFE9C7)]
            let count = Int(min(900, max(220, w * h / 1400)))
            for i in 0..<count {
                var v: [CGFloat] = []
                for _ in 0..<4 {
                    seed = seed &* 6364136223846793005 &+ 1442695040888963407
                    v.append(CGFloat((seed >> 33) & 0xFFFFFF) / CGFloat(0xFFFFFF))
                }
                let p = CGPoint(x: v[0] * w, y: v[1] * h)
                let tint = tints[i % tints.count]
                if i % 37 == 0 {
                    // A few bright stars with a soft halo.
                    let r = 1.3 + v[2] * 1.0, halo = r * 5
                    ctx.fill(Path(ellipseIn: CGRect(x: p.x - halo, y: p.y - halo, width: 2 * halo, height: 2 * halo)),
                             with: .radialGradient(Gradient(colors: [tint.opacity(0.35), tint.opacity(0)]),
                                                   center: p, startRadius: 0, endRadius: halo))
                    ctx.fill(Path(ellipseIn: CGRect(x: p.x - r, y: p.y - r, width: 2 * r, height: 2 * r)), with: .color(tint))
                } else {
                    let r = 0.35 + v[2] * v[2] * 0.9
                    ctx.fill(Path(ellipseIn: CGRect(x: p.x - r, y: p.y - r, width: 2 * r, height: 2 * r)),
                             with: .color(tint.opacity(0.25 + Double(v[3]) * 0.65)))
                }
            }
        }
    }
}

// MARK: - Channel dropdown (themed)

/// The list behind the IN / OUT dropdowns. IN: All or 1-16, channels another brain listens on are dimmed.
/// OUT: Same (= the IN channel) or 1-16; brains may share an OUT channel.
struct StudioChannelMenu: View {
    enum Mode { case input, output }
    @ObservedObject var engine: DrumBridgeEngine
    var mode: Mode = .input
    var close: () -> Void

    var body: some View {
        let isIn = mode == .input
        let current = isIn ? engine.config.brain.channel : engine.config.brain.outChannel
        let taken = isIn ? engine.config.channelsTakenByOthers : []
        VStack(alignment: .leading, spacing: 10) {
            Text("BRAIN \(engine.config.brainIndex + 1) \(isIn ? "IN" : "OUT")").font(.system(size: 10, weight: .bold)).tracking(0.8)
                .foregroundColor(StudioColor.muted)
            cell(isIn ? "All channels" : "Same as IN", on: current == nil, enabled: true, wide: true) { set(nil); close() }
            LazyVGrid(columns: Array(repeating: GridItem(.fixed(48), spacing: 6), count: 4), spacing: 6) {
                ForEach(1...16, id: \.self) { n in
                    cell("\(n)", on: current == n, enabled: !taken.contains(n), wide: false) {
                        set(n); close()
                    }
                    .help(taken.contains(n) ? "Another brain listens on channel \(n)" : (isIn ? "Listen on channel \(n)" : "Send on channel \(n)"))
                }
            }
            Text(isIn ? "The channel this brain listens on. All = every channel no other brain has."
                      : "The channel this brain sends on. Same = the IN channel.")
                .font(.system(size: 10.5)).foregroundColor(StudioColor.muted)
                .fixedSize(horizontal: false, vertical: true)
        }
        .padding(14)
        .frame(width: 242)
        .background(StudioColor.chassis)
        .environment(\.colorScheme, .dark)
    }

    private func set(_ ch: Int?) {
        if mode == .input { engine.setBrainChannel(ch) } else { engine.setBrainOutChannel(ch) }
    }

    private func cell(_ text: String, on: Bool, enabled: Bool, wide: Bool, action: @escaping () -> Void) -> some View {
        Button(action: action) {
            Text(text)
                .font(.system(size: 12, weight: on ? .bold : .medium, design: wide ? .default : .monospaced))
                .foregroundColor(!enabled ? StudioColor.slate.opacity(0.6) : (on ? StudioColor.text : StudioColor.muted))
                .frame(width: wide ? 210 : 48, height: 28)
                .background(RoundedRectangle(cornerRadius: 7).fill(on ? StudioColor.cyan.opacity(0.2) : Color.white.opacity(0.05)))
                .overlay(RoundedRectangle(cornerRadius: 7).stroke(on ? StudioColor.cyan.opacity(0.8) : StudioColor.border, lineWidth: 1))
                .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .disabled(!enabled)
    }
}

// MARK: - MIDI map dropdown (themed, scrolling)

/// The list behind the MIDI MAP dropdown: pick the controller map and the drum plugin it plays.
struct StudioMapMenu: View {
    @ObservedObject var engine: DrumBridgeEngine
    var openEditor: () -> Void
    var close: () -> Void
    @State private var newName = ""

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack(alignment: .top, spacing: 12) {
                column("CONTROLLER MAP",
                       items: engine.config.allDevices.map { ($0.id, $0.name, $0.builtIn) },
                       selected: engine.config.deviceID,
                       pick: { engine.config.deviceID = $0 },
                       delete: { engine.deleteCustomDevice(id: $0) })
                column("DRUM PLUGIN",
                       items: engine.config.allPlugins.map { ($0.id, $0.name, $0.builtIn) },
                       selected: engine.config.pluginID,
                       pick: { engine.config.pluginID = $0 },
                       delete: { engine.deleteCustomPlugin(id: $0) })
            }
            Rectangle().fill(StudioColor.border).frame(height: 1)
            HStack(spacing: 8) {
                TextField("Name a new map", text: $newName)
                    .textFieldStyle(.plain)
                    .font(.system(size: 12))
                    .foregroundColor(StudioColor.text)
                    .padding(.horizontal, 10).padding(.vertical, 6)
                    .background(Capsule().fill(Color.white.opacity(0.05)))
                    .overlay(Capsule().stroke(StudioColor.border, lineWidth: 1))
                pill("Learn it") {
                    engine.newDevice(named: name, empty: true)
                    engine.startAutoLearn()
                    close()
                }
                .help("Starts empty: the brain plays each sound in time and you hit the pad you want for it")
                pill("Write it") {
                    engine.newDevice(named: name, empty: false)
                    close(); openEditor()
                }
                .help("Copies the current map so you can edit it note by note (Settings › Advanced › Map)")
            }
        }
        .padding(14)
        .frame(width: 460)
        .background(StudioColor.chassis)
        .environment(\.colorScheme, .dark)
    }

    private var name: String {
        let n = newName.trimmingCharacters(in: .whitespaces)
        return n.isEmpty ? "My pads \(engine.config.customDevices.count + 1)" : n
    }

    private func pill(_ text: String, action: @escaping () -> Void) -> some View {
        Button(action: action) {
            Text(text).font(.system(size: 11, weight: .bold)).tracking(0.4)
                .foregroundColor(StudioColor.text)
                .padding(.horizontal, 12).padding(.vertical, 6)
                .background(Capsule().fill(StudioColor.cyan.opacity(0.18)))
                .overlay(Capsule().stroke(StudioColor.cyan.opacity(0.7), lineWidth: 1))
        }
        .buttonStyle(.plain)
    }

    private func column(_ title: String, items: [(String, String, Bool)], selected: String,
                        pick: @escaping (String) -> Void, delete: @escaping (String) -> Void) -> some View {
        VStack(alignment: .leading, spacing: 6) {
            Text(title).font(.system(size: 10, weight: .bold)).tracking(0.8).foregroundColor(StudioColor.muted)
            ScrollViewReader { proxy in
                ScrollView {
                    VStack(spacing: 2) {
                        ForEach(items, id: \.0) { item in
                            let on = item.0 == selected
                            HStack(spacing: 6) {
                                Circle().fill(on ? StudioColor.cyan : StudioColor.slate.opacity(0.6))
                                    .frame(width: 6, height: 6)
                                    .shadow(color: on ? StudioColor.cyan.opacity(0.8) : .clear, radius: 3)
                                Text(item.1).font(.system(size: 12, weight: on ? .semibold : .regular))
                                    .foregroundColor(on ? StudioColor.text : StudioColor.muted)
                                    .lineLimit(1).truncationMode(.middle)
                                Spacer(minLength: 4)
                                if !item.2 {
                                    Button { delete(item.0) } label: {
                                        Image(systemName: "trash").font(.system(size: 10)).foregroundColor(StudioColor.slate)
                                    }
                                    .buttonStyle(.plain).help("Delete this map")
                                }
                            }
                            .padding(.horizontal, 8).padding(.vertical, 6)
                            .background(RoundedRectangle(cornerRadius: 6).fill(on ? StudioColor.cyan.opacity(0.14) : Color.clear))
                            .contentShape(Rectangle())
                            .onTapGesture { pick(item.0) }
                            .id(item.0)
                        }
                    }
                    .padding(4)
                }
                .frame(height: 190)
                .background(RoundedRectangle(cornerRadius: 10).fill(Color.black.opacity(0.25)))
                .overlay(RoundedRectangle(cornerRadius: 10).stroke(StudioColor.border, lineWidth: 1))
                .onAppear { proxy.scrollTo(selected, anchor: .center) }
            }
        }
        .frame(maxWidth: .infinity, alignment: .leading)
    }
}

#if DEBUG
struct StudioView_Previews: PreviewProvider {
    static var previews: some View {
        StudioView(engine: DrumBridgeEngine()).frame(width: 960, height: 560)
    }
}
#endif
