import ReplayKit
import CoreMedia
import AudioToolbox

/// Runs while a Web Tap broadcast is on (started from Control Center or the Web Tap app).
/// iOS hands it everything the phone is playing; it passes that sound to the plugin through the shared pipe.
/// The screen pictures iOS also sends are ignored.
class SampleHandler: RPBroadcastSampleHandler {
    private var pipe: OpaquePointer?
    private var scratch = [Float](repeating: 0, count: 4096 * 2)

    override func broadcastStarted(withSetupInfo setupInfo: [String: NSObject]?) {
        pipe = WebTapShared.openBroadcastPipe()
        if pipe == nil {
            let error = NSError(domain: "WebTap", code: 1, userInfo: [NSLocalizedFailureReasonErrorKey: "Web Tap could not open its shared folder."])
            finishBroadcastWithError(error)
        }
    }

    override func broadcastFinished() {
        if let pipe = pipe { sharedtap_close(pipe) }
        pipe = nil
    }

    override func processSampleBuffer(_ sampleBuffer: CMSampleBuffer, with sampleBufferType: RPSampleBufferType) {
        guard sampleBufferType == .audioApp, let pipe = pipe,
              let format = CMSampleBufferGetFormatDescription(sampleBuffer),
              let asbdPointer = CMAudioFormatDescriptionGetStreamBasicDescription(format) else { return }
        let asbd = asbdPointer.pointee
        guard asbd.mFormatID == kAudioFormatLinearPCM, asbd.mChannelsPerFrame >= 1 else { return }
        let channels = Int(asbd.mChannelsPerFrame)
        let planar = asbd.mFormatFlags & kAudioFormatFlagIsNonInterleaved != 0
        let isFloat = asbd.mFormatFlags & kAudioFormatFlagIsFloat != 0
        let bigEndian = asbd.mFormatFlags & kAudioFormatFlagIsBigEndian != 0
        let bits = Int(asbd.mBitsPerChannel)
        guard (isFloat && bits == 32) || (!isFloat && (bits == 16 || bits == 32)) else { return }
        let bytesPerSample = bits / 8
        let frames = CMSampleBufferGetNumSamples(sampleBuffer)
        guard frames > 0 else { return }

        let bufferCount = planar ? channels : 1
        let list = AudioBufferList.allocate(maximumBuffers: bufferCount)
        defer { free(list.unsafeMutablePointer) }
        var block: CMBlockBuffer?
        let status = CMSampleBufferGetAudioBufferListWithRetainedBlockBuffer(
            sampleBuffer, bufferListSizeNeededOut: nil, bufferListOut: list.unsafeMutablePointer,
            bufferListSize: AudioBufferList.sizeInBytes(maximumBuffers: bufferCount),
            blockBufferAllocator: nil, blockBufferMemoryAllocator: nil,
            flags: kCMSampleBufferFlag_AudioBufferList_Assure16ByteAlignment, blockBufferOut: &block)
        guard status == noErr, list.count >= 1 else { return }

        // Reads one sample as a float, whatever format iOS delivered.
        func sample(_ raw: UnsafeRawPointer, _ index: Int) -> Float {
            let p = raw + index * bytesPerSample
            if isFloat {
                var v = p.loadUnaligned(as: UInt32.self)
                if bigEndian { v = v.byteSwapped }
                return Float(bitPattern: v)
            } else if bits == 16 {
                var v = p.loadUnaligned(as: UInt16.self)
                if bigEndian { v = v.byteSwapped }
                return Float(Int16(bitPattern: v)) / 32768
            } else {
                var v = p.loadUnaligned(as: UInt32.self)
                if bigEndian { v = v.byteSwapped }
                return Float(Int32(bitPattern: v)) / 2147483648
            }
        }
        guard let first = list[0].mData else { return }
        let second: UnsafeMutableRawPointer? = planar && list.count > 1 ? list[1].mData : nil
        let available0 = Int(list[0].mDataByteSize) / bytesPerSample / (planar ? 1 : channels)
        let total = min(frames, available0)

        var done = 0
        let chunk = scratch.count / 2
        while done < total {
            let n = min(chunk, total - done)
            scratch.withUnsafeMutableBufferPointer { out in
                for i in 0..<n {
                    let f = done + i
                    let l: Float, r: Float
                    if planar {
                        l = sample(first, f)
                        r = second != nil ? sample(UnsafeRawPointer(second!), f) : l
                    } else {
                        l = sample(first, f * channels)
                        r = channels > 1 ? sample(first, f * channels + 1) : l
                    }
                    out[i * 2] = l
                    out[i * 2 + 1] = r
                }
                sharedtap_write(pipe, out.baseAddress, Int32(n), asbd.mSampleRate)
            }
            done += n
        }
    }
}
