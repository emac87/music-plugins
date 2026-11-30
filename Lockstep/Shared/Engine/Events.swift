import Foundation

/// One scheduled MIDI message, placed in beats from the pattern start.
public struct TimedEvent: Equatable {
    public var beat: Double
    public var status: UInt8
    public var data1: UInt8
    public var data2: UInt8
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
    public static func compile(_ p: Pattern, settings s: Settings, role: Role, wrap: Bool = true) -> [TimedEvent] {
        var ev: [TimedEvent] = []
        let length = Double(p.bars) * 4
        let ch = UInt8(max(0, min(15, s.channel(role) - 1)))
        let lf = lengthScale(s.length(role))
        switch role {
        case .drums:
            for h in p.drums {
                let b = (Double(h.step) + h.micro) * 0.25 + (h.micro == 0 ? swingDelay(h.step, s.swing) : 0)
                let off = min(b + 0.1 * lf, length - 0.0001)
                let v = scaledVelocity(h.velocity, knob: s.drumVelocity, step: h.step, salt: h.voice.rawValue + 1)
                let note = s.note(for: h.voice)
                ev.append(TimedEvent(beat: b, status: 0x90 | ch, data1: note, data2: v))
                ev.append(TimedEvent(beat: off, status: 0x80 | ch, data1: note, data2: 0))
            }
        case .melody, .bass:
            let notes = role == .melody ? p.melody : p.bass
            let knob = s.velocity(role)
            for n in notes {
                let b = Double(n.step) * 0.25 + swingDelay(n.step, s.swing)
                var end = b + Double(n.length) * 0.25 * lf - 0.02
                end = max(b + 0.04, end)
                // Notes that run past the loop end wrap around to the start.
                let wrapped = wrap && end >= length ? end - length : end
                let v = scaledVelocity(n.velocity, knob: knob, step: n.step, salt: role == .melody ? 31 : 57)
                ev.append(TimedEvent(beat: b, status: 0x90 | ch, data1: n.pitch, data2: v))
                ev.append(TimedEvent(beat: wrapped, status: 0x80 | ch, data1: n.pitch, data2: 0))
            }
        }
        // Note-offs first at equal times so re-triggers aren't cut.
        return ev.sorted { a, b in
            if a.beat != b.beat { return a.beat < b.beat }
            return (a.status & 0xF0) < (b.status & 0xF0)
        }
    }
}

/// Standard MIDI File (type 1) writer: tracks for drums, melody and bass.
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

        var out: [UInt8] = Array("MThd".utf8) + be32(6) + be16(1) + be16(3) + be16(ppq)
        out += track("Lockstep Drums", EventCompiler.compile(p, settings: s, role: .drums, wrap: false), tempoMeta: true)
        out += track("Lockstep Melody", EventCompiler.compile(p, settings: s, role: .melody, wrap: false), tempoMeta: false)
        out += track("Lockstep Bass", EventCompiler.compile(p, settings: s, role: .bass, wrap: false), tempoMeta: false)
        return Data(out)
    }
}
