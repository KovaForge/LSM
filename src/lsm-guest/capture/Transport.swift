import Darwin
import Foundation

// Only reachable by the VM account over SSH. A video consumer and the input relay
// use separate connections so a large frame cannot delay an input verification.
func listenSocket(_ path: String) throws -> Int32 {
    var address = sockaddr_un()
    address.sun_family = sa_family_t(AF_UNIX)
    let name = path.utf8CString.map { UInt8(bitPattern: $0) }
    guard name.count <= MemoryLayout.size(ofValue: address.sun_path) else {
        throw POSIXError(.ENAMETOOLONG)
    }
    withUnsafeMutableBytes(of: &address.sun_path) { $0.copyBytes(from: name) }
    address.sun_len = UInt8(MemoryLayout<sockaddr_un>.size)
    let fd = socket(AF_UNIX, SOCK_STREAM, 0)
    guard fd >= 0 else { throw POSIXError(.EIO) }
    unlink(path)
    let length = socklen_t(address.sun_len)
    let bound = withUnsafePointer(to: &address) {
        $0.withMemoryRebound(to: sockaddr.self, capacity: 1) {
            bind(fd, $0, length)
        }
    }
    guard bound == 0, listen(fd, 4) == 0 else {
        close(fd)
        throw POSIXError(.EIO)
    }
    return fd
}

final class Connection: @unchecked Sendable {
    private let fd: Int32

    init(_ fd: Int32) {
        self.fd = fd
        var yes: Int32 = 1
        setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &yes, socklen_t(MemoryLayout.size(ofValue: yes)))
        var timeout = timeval(tv_sec: 3, tv_usec: 0)
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, socklen_t(MemoryLayout.size(ofValue: timeout)))
    }

    deinit { close(fd) }

    func line() -> String? {
        var bytes = [UInt8]()
        while bytes.count < 512 {
            var byte: UInt8 = 0
            let n = read(fd, &byte, 1)
            if n < 0 && errno == EINTR { continue }
            guard n == 1 else { return nil }
            if byte == 10 { return String(bytes: bytes, encoding: .utf8) }
            bytes.append(byte)
        }
        return nil
    }

    func send(_ line: String) -> Bool { send(Data((line + "\n").utf8)) }

    func send(_ data: Data) -> Bool {
        data.withUnsafeBytes { bytes in
            var offset = 0
            while offset < bytes.count {
                guard let start = bytes.baseAddress else { return false }
                let n = write(fd, start.advanced(by: offset), bytes.count - offset)
                if n < 0 && errno == EINTR { continue }
                guard n > 0 else { return false }
                offset += n
            }
            return true
        }
    }
}

struct Frame: Sendable {
    let width: Int
    let height: Int
    let compressed: Bool
    let bytes: Data
}

// Drop obsolete frames under backpressure. Keep one frame per stream and send
// changed scene metadata ahead of its frames. Only the writer touches the socket.
final class VideoMailbox: @unchecked Sendable {
    private let condition = NSCondition()
    private var allowed: [UInt32: UUID] = [:]
    private var frames: [UInt32: Frame] = [:]
    private var order: [UInt32] = []
    private var scene: String?
    private var clipboard: String?
    private var notice: String?
    private var ended = false

    func update(_ line: String, allowed next: [UInt32: UUID]) {
        condition.lock()
        scene = line
        frames = frames.filter { next[$0.key] == allowed[$0.key] && next[$0.key] != nil }
        order.removeAll { frames[$0] == nil }
        allowed = next
        condition.signal()
        condition.unlock()
    }

    func push(_ frame: Frame, id: UInt32, token: UUID) {
        condition.lock()
        if !ended, allowed[id] == token {
            if frames[id] == nil { order.append(id) }
            frames[id] = frame
            condition.signal()
        }
        condition.unlock()
    }

    func copy(_ line: String) {
        condition.lock()
        clipboard = line
        condition.signal()
        condition.unlock()
    }

    func report(_ message: String) {
        condition.lock()
        notice = "D " + message.components(separatedBy: .newlines).joined(separator: " ")
        condition.signal()
        condition.unlock()
    }

    var stopped: Bool {
        condition.lock()
        defer { condition.unlock() }
        return ended
    }

    func finish() {
        condition.lock()
        ended = true
        condition.signal()
        condition.unlock()
    }

    func write(to peer: Connection) {
        defer { finish() }
        guard peer.send("H 1") else { return }
        while true {
            condition.lock()
            if !ended, scene == nil, clipboard == nil, notice == nil, order.isEmpty {
                _ = condition.wait(until: Date(timeIntervalSinceNow: 1))
            }
            let done = ended
            let nextScene = scene
            let nextClip = clipboard
            let nextNotice = notice
            scene = nil
            clipboard = nil
            notice = nil
            let nextID = order.isEmpty ? nil : order.removeFirst()
            let frame = nextID.flatMap { frames.removeValue(forKey: $0) }
            condition.unlock()
            if let nextNotice, !peer.send(nextNotice) { return }
            if done { return }
            if let nextScene, !peer.send(nextScene) { return }
            if let nextClip, !peer.send(nextClip) { return }
            if let id = nextID, let frame {
                guard peer.send("F \(id) \(frame.width) \(frame.height) \(frame.compressed ? 1 : 0) \(frame.bytes.count)"),
                      peer.send(frame.bytes) else { return }
            } else if nextScene == nil, nextClip == nil, nextNotice == nil, !peer.send("K") { return }
        }
    }
}
