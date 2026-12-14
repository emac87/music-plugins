import Foundation
import os

/// Plays compiled events against the host's beat clock. Render-thread safe: no allocation,
/// buffers are swapped under a try-lock.
public final class PlaybackKernel {
    /// `port`: 0 = only the main output; n > 0 = the part's own output (send it on both).
    public typealias Out = (_ frameOffset: Int, _ status: UInt8, _ d1: UInt8, _ d2: UInt8, _ port: UInt8) -> Void

    private static let capacity = 65_536
    private var bufs: [UnsafeMutablePointer<TimedEvent>]
    private var counts = [0, 0]
    private var lengths = [8.0, 8.0]
    private var front = 0
    private var pendingSwap = false
    private var lock = os_unfair_lock()

    private let active = UnsafeMutablePointer<Bool>.allocate(capacity: 16 * 128)
    private let activePort = UnsafeMutablePointer<UInt8>.allocate(capacity: 16 * 128)
    private var lastEnd: Double = -1
    private var wasPlaying = false
    private var flushRequested = false
    // Audition (a single note sent right away, even when the host is stopped).
    private var auditionStatus: Int = -1, auditionNote: UInt8 = 0, auditionVel: UInt8 = 0
    private var heldStatus: Int = -1, heldNote: UInt8 = 0
    private var heldFrames = 0
    private var auditionPort: UInt8 = 0, auditionNextPort: UInt8 = 0

    /// Last rendered position in the loop (beats), for the UI playhead. -1 when stopped.
    public private(set) var playheadBeat: Double = -1
    public private(set) var loopLength: Double = 8

    public init() {
        bufs = [.allocate(capacity: Self.capacity), .allocate(capacity: Self.capacity)]
        active.initialize(repeating: false, count: 16 * 128)
        activePort.initialize(repeating: 0, count: 16 * 128)
    }

    deinit {
        bufs.forEach { $0.deallocate() }
        active.deallocate()
        activePort.deallocate()
    }

    /// Main thread: hand over a new event list.
    public func load(_ events: [TimedEvent], lengthBeats: Double) {
        os_unfair_lock_lock(&lock)
        let back = 1 - front
        let n = min(events.count, Self.capacity)
        for i in 0..<n { bufs[back][i] = events[i] }
        counts[back] = n
        lengths[back] = max(0.25, lengthBeats)
        pendingSwap = true
        os_unfair_lock_unlock(&lock)
    }

    /// Main thread: play one note now (note-on; the kernel sends the note-off ~0.3 s later).
    public func audition(status: UInt8, note: UInt8, velocity: UInt8, port: UInt8 = 0) {
        auditionNote = note; auditionVel = velocity; auditionNextPort = port
        auditionStatus = Int(status)          // written last: the render thread checks this
    }

    /// Main thread: silence anything hanging (e.g. after a role change).
    public func requestFlush() { flushRequested = true }

    private func allOff(_ out: Out) {
        for ch in 0..<16 {
            for n in 0..<128 where active[ch * 128 + n] {
                out(0, 0x80 | UInt8(ch), UInt8(n), 0, activePort[ch * 128 + n])
                active[ch * 128 + n] = false
            }
        }
    }

    /// Render thread. `beat` = host beat position at the first frame.
    public func process(beat: Double, tempo: Double, sampleRate: Double, frames: Int, playing: Bool, out: Out) {
        if os_unfair_lock_trylock(&lock) {
            if pendingSwap { front = 1 - front; pendingSwap = false; flushRequested = true }
            os_unfair_lock_unlock(&lock)
        }
        if flushRequested { allOff(out); flushRequested = false }
        if heldStatus >= 0 {
            heldFrames -= frames
            if heldFrames <= 0 { out(0, UInt8(0x80 | (heldStatus & 0x0F)), heldNote, 0, auditionPort); heldStatus = -1 }
        }
        if auditionStatus >= 0 {
            let st = auditionStatus; auditionStatus = -1
            if heldStatus >= 0 { out(0, UInt8(0x80 | (heldStatus & 0x0F)), heldNote, 0, auditionPort) }
            auditionPort = auditionNextPort
            out(0, UInt8(st), auditionNote, auditionVel, auditionPort)
            heldStatus = st; heldNote = auditionNote
            heldFrames = Int(max(1000, sampleRate) * 0.3)
        }

        guard playing, tempo > 0, sampleRate > 0 else {
            if wasPlaying { allOff(out) }
            wasPlaying = false; lastEnd = -1; playheadBeat = -1
            return
        }
        let bpf = tempo / 60 / sampleRate
        let span = Double(frames) * bpf
        // Jumped (locate / loop in the host)? Release held notes.
        if wasPlaying && abs(beat - lastEnd) > max(0.01, span * 0.5) { allOff(out) }
        wasPlaying = true
        lastEnd = beat + span

        let buf = bufs[front], count = counts[front], L = lengths[front]
        loopLength = L
        var a = beat.truncatingRemainder(dividingBy: L)
        if a < 0 { a += L }
        playheadBeat = a

        func window(_ from: Double, _ to: Double, _ frameBase: Double) {
            // Events are sorted by beat: binary-search the window start.
            var lo = 0, hi = count
            while lo < hi { let m = (lo + hi) / 2; if buf[m].beat < from { lo = m + 1 } else { hi = m } }
            for i in lo..<count {
                let e = buf[i]
                if e.beat >= to { break }
                let off = Int(((e.beat - from) / bpf + frameBase).rounded(.down))
                let ch = Int(e.status & 0x0F), key = ch * 128 + Int(e.data1)
                if e.status & 0xF0 == 0x90 {
                    if active[key] { out(max(0, min(frames - 1, off)), 0x80 | UInt8(ch), e.data1, 0, activePort[key]) }
                    out(max(0, min(frames - 1, off)), e.status, e.data1, e.data2, e.port)
                    active[key] = true; activePort[key] = e.port
                } else if active[key] {
                    out(max(0, min(frames - 1, off)), e.status, e.data1, 0, activePort[key])
                    active[key] = false
                }
            }
        }
        let b = a + span
        if b <= L {
            window(a, b, 0)
        } else {
            window(a, L, 0)
            window(0, b - L, (L - a) / bpf)
        }
    }
}
