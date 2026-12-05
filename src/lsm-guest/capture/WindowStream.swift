import Compression
import CoreMedia
import CoreVideo
import Foundation
import ScreenCaptureKit

final class WindowOutput: NSObject, SCStreamOutput, SCStreamDelegate, Sendable {
    let id: CGWindowID
    let token: UUID
    let mailbox: VideoMailbox
    private let failure: @Sendable (CGWindowID, UUID, any Error) -> Void

    init(id: CGWindowID, token: UUID, mailbox: VideoMailbox,
         failure: @escaping @Sendable (CGWindowID, UUID, any Error) -> Void) {
        self.id = id
        self.token = token
        self.mailbox = mailbox
        self.failure = failure
    }

    func stream(_ stream: SCStream, didStopWithError error: any Error) {
        failure(id, token, error)
    }

    func stream(_ stream: SCStream, didOutputSampleBuffer sample: CMSampleBuffer, of type: SCStreamOutputType) {
        guard type == .screen, sample.isValid,
              let info = (CMSampleBufferGetSampleAttachmentsArray(sample, createIfNecessary: false)
                          as? [[SCStreamFrameInfo: Any]])?.first,
              let status = info[.status] as? Int, status == SCFrameStatus.complete.rawValue,
              let pixels = sample.imageBuffer,
              CVPixelBufferGetPixelFormatType(pixels) == kCVPixelFormatType_32BGRA else { return }

        let w = CVPixelBufferGetWidth(pixels), h = CVPixelBufferGetHeight(pixels)
        guard (1...4096).contains(w), (1...4096).contains(h) else { return }
        guard CVPixelBufferLockBaseAddress(pixels, .readOnly) == kCVReturnSuccess else { return }
        defer { CVPixelBufferUnlockBaseAddress(pixels, .readOnly) }
        guard let source = CVPixelBufferGetBaseAddress(pixels) else { return }
        let stride = CVPixelBufferGetBytesPerRow(pixels)
        let size = w * h * 4
        var raw = Data(count: size)
        raw.withUnsafeMutableBytes { dst in
            guard let base = dst.baseAddress else { return }
            for y in 0..<h {
                base.advanced(by: y * w * 4).copyMemory(from: source.advanced(by: y * stride), byteCount: w * 4)
            }
        }

        var packed = Data(count: size)
        let count = packed.withUnsafeMutableBytes { dst in
            raw.withUnsafeBytes { src -> Int in
                guard let out = dst.bindMemory(to: UInt8.self).baseAddress,
                      let input = src.bindMemory(to: UInt8.self).baseAddress else { return 0 }
                return compression_encode_buffer(out, size, input, size, nil, COMPRESSION_LZ4_RAW)
            }
        }
        if count > 0 && count < size {
            packed.count = count
            mailbox.push(Frame(width: w, height: h, compressed: true, bytes: packed), id: id, token: token)
        } else {
            mailbox.push(Frame(width: w, height: h, compressed: false, bytes: raw), id: id, token: token)
        }
    }
}
