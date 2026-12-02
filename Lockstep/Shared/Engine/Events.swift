import Foundation

/// One scheduled MIDI message, placed in beats from the pattern start.
public struct TimedEvent: Equatable {
    public var beat: Double
    public var status: UInt8
    public var data1: UInt8
    public var data2: UInt8
    /// MIDI output port: 0 = "All parts", 1… = the part's own port.
    public var port: UInt8 = 0
}

public enum EventCompiler {
    static func swingDelay(_ step: Int, _ swing: Double) -> Double {
        step % 2 == 1 ? swing * 0.25 * 0.66 : 0
    }

    /// Length knob 0…1 → multiplier 0.25…1.75 (0.5 = as generated).
    static func lengthScale(_ k: Double) -> Double { 0.25 + 1.5 * max(0, min(1, k)) }

    /// Velocity knob 0…1 → scales the generated velocity (0.5 = as generated), plus a little humanize.
    static func scaledVelocity(_ v: UInt8, knob: Double, step: Int, salt: Int) -> UInt8 {
        let k = max(0, min(1, knob))
        let gain = 0.35 + 1.3 * k
        var h = UInt32(truncatingIfNeeded: step &* 2654435761 &+ salt &* 40503)
        h ^= h >> 13
        let jitter = Double(Int(h % 9) - 4)          // ±4, the same every loop
        return UInt8(max(1, min(127, Int((Double(v) * gain + jitter).rounded()))))
    }

    /// Flattens one part of the pattern into sorted note-on/off events (beats, 4/4: one bar = 4 beats).
    public static func compile(_ p: Pattern, settings s: Settings, part id: String, wrap: Bool = true) -> [TimedEvent] {
        guard let part = s.part(id) else { return [] }
        var ev: [TimedEvent] = []
        let length = Double(p.bars) * 4
        let ch = UInt8(max(0, min(15, part.channel - 1)))
        let port = UInt8((s.index(of: id) ?? 0) + 1)
        let lf = lengthScale(part.length)
        switch part.kind {
        case .drums:
            for h in p.hits(id) {
                let b = (Double(h.step) + h.micro) * 0.25 + (h.micro == 0 ? swingDelay(h.step, s.swing) : 0)
                let off = min(b + 0.1 * lf, length - 0.0001)
                let v = scaledVelocity(h.velocity, knob: part.velocity, step: h.step, salt: h.voice.rawValue + 1)
                let note = part.note(for: h.voice)
                ev.append(TimedEvent(beat: b, status: 0x90 | ch, data1: note, data2: v, port: port))
                ev.append(TimedEvent(beat: off, status: 0x80 | ch, data1: note, data2: 0, port: port))
            }
        case .melody, .bass:
            let salt = (part.kind == .melody ? 31 : 57) + 7 * s.layer(of: id)
            for n in p.notes(id) {
                let b = Double(n.step) * 0.25 + swingDelay(n.step, s.swing)
                var end = b + Double(n.length) * 0.25 * lf - 0.02
                end = max(b + 0.04, end)
                // Notes that run past the loop end wrap around to the start.
                let wrapped = wrap && end >= length ? end - length : end
                let v = scaledVelocity(n.velocity, knob: part.velocity, step: n.step, salt: salt)
                ev.append(TimedEvent(beat: b, status: 0x90 | ch, data1: n.pitch, data2: v, port: port))
                ev.append(TimedEvent(beat: wrapped, status: 0x80 | ch, data1: n.pitch, data2: 0, port: port))
            }
        }
        return sorted(ev)
    }

    /// Every part (or just one) merged into one sorted list.
    public static func compile(_ p: Pattern, settings s: Settings, parts ids: [String], wrap: Bool = true) -> [TimedEvent] {
        sorted(ids.flatMap { compile(p, settings: s, part: $0, wrap: wrap) })
    }

    /// Note-offs first at equal times so re-triggers aren't cut.
    static func sorted(_ ev: [TimedEvent]) -> [TimedEvent] {
        ev.sorted { a, b in
            if a.beat != b.beat { return a.beat < b.beat }
            return (a.status & 0xF0) < (b.status & 0xF0)
        }
    }
}

/// Standard MIDI File (type 1) writer: one track per part.
public enum MIDIFileWriter {
    public static func data(_ p: Pattern, settings s: Settings, tempo: Double, loops: Int = 1) -> Data {
        let ppq = 480
        func vlq(_ v: Int) -> [UInt8] {
            var v = v, bytes: [UInt8] = [UInt8(v & 0x7F)]
            v >>= 7
            while v > 0 { bytes.insert(UInt8((v & 0x7F) | 0x80), at: 0); v >>= 7 }
            return bytes
        }
        func be32(_ v: Int) -> [UInt8] { [UInt8(v >> 24 & 0xFF), UInt8(v >> 16 & 0xFF), UInt8(v >> 8 & 0xFF), UInt8(v & 0xFF)] }
        func be16(_ v: Int) -> [UInt8] { [UInt8(v >> 8 & 0xFF), UInt8(v & 0xFF)] }

        func track(_ name: String, _ events: [TimedEvent], tempoMeta: Bool) -> [UInt8] {
            var body: [UInt8] = [0x00, 0xFF, 0x03] + vlq(name.utf8.count) + Array(name.utf8)
            if tempoMeta {
                let us = Int(60_000_000 / max(20, tempo))
                body += [0x00, 0xFF, 0x51, 0x03, UInt8(us >> 16 & 0xFF), UInt8(us >> 8 & 0xFF), UInt8(us & 0xFF)]
                body += [0x00, 0xFF, 0x58, 0x04, 4, 2, 24, 8]
            }
            let len = Double(p.bars) * 4
            var all: [(Int, TimedEvent)] = []
            for l in 0..<max(1, loops) {
                for e in events { all.append((Int(((e.beat + Double(l) * len) * Double(ppq)).rounded()), e)) }
            }
            all.sort { $0.0 != $1.0 ? $0.0 < $1.0 : ($0.1.status & 0xF0) < ($1.1.status & 0xF0) }
            var last = 0
            for (t, e) in all {
                body += vlq(max(0, t - last)) + [e.status, e.data1, e.data2]
                last = t
            }
            body += [0x00, 0xFF, 0x2F, 0x00]
            return Array("MTrk".utf8) + be32(body.count) + body
        }

        var out: [UInt8] = Array("MThd".utf8) + be32(6) + be16(1) + be16(max(1, s.parts.count)) + be16(ppq)
        if s.parts.isEmpty { out += track("Lockstep", [], tempoMeta: true) }
        for (i, part) in s.parts.enumerated() {
            out += track("Lockstep \(s.name(of: part.id))", EventCompiler.compile(p, settings: s, part: part.id, wrap: false), tempoMeta: i == 0)
        }
        return Data(out)
    }
}
