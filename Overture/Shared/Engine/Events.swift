import Foundation

/// One scheduled MIDI message, placed in beats from the piece start.
public struct TimedEvent: Equatable {
    public var beat: Double
    public var status: UInt8
    public var data1: UInt8
    public var data2: UInt8
    /// MIDI output port: 0 = "All parts", 1… = the part's own port.
    public var port: UInt8 = 0
}

public enum EventCompiler {
    /// Level knob 0…1 → velocity gain (0.5 = as written).
    static func scaled(_ v: Int, _ knob: Double, _ salt: Int) -> UInt8 {
        let gain = 0.35 + 1.3 * max(0, min(1, knob))
        var h = UInt32(truncatingIfNeeded: salt &* 2654435761)
        h ^= h >> 13
        let jitter = Double(Int(h % 7) - 3)       // small, the same every loop
        return UInt8(max(1, min(127, Int((Double(v) * gain + jitter).rounded()))))
    }

    /// One part's notes as sorted note-on/off events, on its channel and its own output port.
    public static func compile(_ piece: Piece, settings s: Settings, part id: PartID) -> [TimedEvent] {
        let ps = s.part(id)
        let ch = UInt8(max(0, min(15, ps.channel - 1)))
        let port = UInt8(id.index + 1)
        let end = piece.lengthBeats
        var ev: [TimedEvent] = []
        for (k, n) in (piece.notes[id] ?? []).enumerated() {
            let p = n.pitch + 12 * ps.octave
            guard (0...127).contains(p) else { continue }
            let v = scaled(n.velocity, ps.level, k &* 31 &+ id.index)
            let off = min(n.start + max(0.03, n.length), end - 0.0005)
            ev.append(TimedEvent(beat: n.start, status: 0x90 | ch, data1: UInt8(p), data2: v, port: port))
            ev.append(TimedEvent(beat: off, status: 0x80 | ch, data1: UInt8(p), data2: 0, port: port))
        }
        return ev
    }

    /// Every audible part merged into one sorted list.
    public static func compileAll(_ piece: Piece, settings s: Settings) -> [TimedEvent] {
        sorted(PartID.allCases.filter { s.audible($0) }.flatMap { compile(piece, settings: s, part: $0) })
    }

    /// Note-offs first at equal times so re-triggers aren't cut.
    static func sorted(_ ev: [TimedEvent]) -> [TimedEvent] {
        ev.sorted { a, b in
            if a.beat != b.beat { return a.beat < b.beat }
            return (a.status & 0xF0) < (b.status & 0xF0)
        }
    }
}

/// Standard MIDI File (type 1) writer: one track per audible part, with its General MIDI program.
public enum MIDIFileWriter {
    public static func data(_ piece: Piece, settings s: Settings, tempo: Double) -> Data {
        let ppq = 480
        func vlq(_ v: Int) -> [UInt8] {
            var v = v, bytes: [UInt8] = [UInt8(v & 0x7F)]
            v >>= 7
            while v > 0 { bytes.insert(UInt8((v & 0x7F) | 0x80), at: 0); v >>= 7 }
            return bytes
        }
        func be32(_ v: Int) -> [UInt8] { [UInt8(v >> 24 & 0xFF), UInt8(v >> 16 & 0xFF), UInt8(v >> 8 & 0xFF), UInt8(v & 0xFF)] }
        func be16(_ v: Int) -> [UInt8] { [UInt8(v >> 8 & 0xFF), UInt8(v & 0xFF)] }
        func chunk(_ body: [UInt8]) -> [UInt8] { Array("MTrk".utf8) + be32(body.count) + body }

        // Track 1: tempo, time signature, name, section markers.
        var meta: [UInt8] = []
        let title = "Overture – \(s.style.title) in \(s.keyName)"
        meta += [0x00, 0xFF, 0x03] + vlq(title.utf8.count) + Array(title.utf8)
        let us = Int(60_000_000 / max(20, tempo))
        meta += [0x00, 0xFF, 0x51, 0x03, UInt8(us >> 16 & 0xFF), UInt8(us >> 8 & 0xFF), UInt8(us & 0xFF)]
        meta += [0x00, 0xFF, 0x58, 0x04, UInt8(piece.beatsPerBar), 2, 24, 8]
        var last = 0
        for sec in piece.sections {
            let t = sec.startBar * piece.beatsPerBar * ppq
            let label = "Section \(sec.letter)"
            meta += vlq(t - last) + [0xFF, 0x06] + vlq(label.utf8.count) + Array(label.utf8)
            last = t
        }
        meta += vlq(max(0, Int(piece.lengthBeats) * ppq - last)) + [0xFF, 0x2F, 0x00]
        var tracks: [[UInt8]] = [chunk(meta)]

        for id in PartID.allCases where s.audible(id) {
            let ch = UInt8(max(0, min(15, s.part(id).channel - 1)))
            var body: [UInt8] = [0x00, 0xFF, 0x03] + vlq(id.title.utf8.count) + Array(id.title.utf8)
            body += [0x00, 0xC0 | ch, id.gmProgram]
            let ev = EventCompiler.sorted(EventCompiler.compile(piece, settings: s, part: id))
            var t0 = 0
            for e in ev {
                let t = Int((e.beat * Double(ppq)).rounded())
                body += vlq(max(0, t - t0)) + [e.status, e.data1, e.data2]
                t0 = t
            }
            body += [0x00, 0xFF, 0x2F, 0x00]
            tracks.append(chunk(body))
        }
        var out: [UInt8] = Array("MThd".utf8) + be32(6) + be16(1) + be16(tracks.count) + be16(ppq)
        for t in tracks { out += t }
        return Data(out)
    }
}
