import AppKit
import ApplicationServices
import Foundation

// Wakes the scene loop when windows change, instead of having it look every few hundred
// milliseconds: Accessibility reports windows each app creates, moves, resizes, closes and
// focuses, and NSWorkspace reports apps that launch, quit, hide and come to the front. The loop
// still looks on its own now and then, for what no notification covers (tooltips, for one).
@MainActor
final class SceneWaker {
    private var pending = false
    private var waiter: (id: Int, continuation: CheckedContinuation<Void, Never>)?
    private var next = 0
    private var observers: [pid_t: AXObserver] = [:]
    private var tokens: [NSObjectProtocol] = []

    private static let notifications = [
        kAXWindowCreatedNotification, kAXUIElementDestroyedNotification, kAXFocusedWindowChangedNotification,
        kAXMainWindowChangedNotification, kAXWindowMovedNotification, kAXWindowResizedNotification,
        kAXWindowMiniaturizedNotification, kAXWindowDeminiaturizedNotification, kAXSheetCreatedNotification,
        kAXMenuOpenedNotification, kAXMenuClosedNotification, kAXApplicationActivatedNotification,
        kAXApplicationHiddenNotification, kAXApplicationShownNotification, kAXTitleChangedNotification,
    ]

    func start() {
        let center = NSWorkspace.shared.notificationCenter
        for name in [NSWorkspace.didLaunchApplicationNotification, NSWorkspace.didTerminateApplicationNotification,
                     NSWorkspace.didActivateApplicationNotification, NSWorkspace.didHideApplicationNotification,
                     NSWorkspace.didUnhideApplicationNotification] {
            tokens.append(center.addObserver(forName: name, object: nil, queue: .main) { [weak self] _ in
                MainActor.assumeIsolated {
                    self?.watchApps()
                    self?.kick()
                }
            })
        }
        watchApps()
    }

    func stop() {
        for token in tokens { NSWorkspace.shared.notificationCenter.removeObserver(token) }
        tokens.removeAll()
        for observer in observers.values {
            CFRunLoopRemoveSource(CFRunLoopGetMain(), AXObserverGetRunLoopSource(observer), .defaultMode)
        }
        observers.removeAll()
    }

    // One observer per regular app; apps that quit drop theirs.
    private func watchApps() {
        let apps = NSWorkspace.shared.runningApplications.filter {
            $0.activationPolicy == .regular && $0.isFinishedLaunching
        }
        let pids = Set(apps.map(\.processIdentifier))
        for (pid, observer) in observers where !pids.contains(pid) {
            CFRunLoopRemoveSource(CFRunLoopGetMain(), AXObserverGetRunLoopSource(observer), .defaultMode)
            observers[pid] = nil
        }
        let me = Unmanaged.passUnretained(self).toOpaque()
        for pid in pids where observers[pid] == nil && pid != getpid() {
            var created: AXObserver?
            let callback: AXObserverCallback = { _, _, _, refcon in
                guard let refcon else { return }
                let waker = Unmanaged<SceneWaker>.fromOpaque(refcon).takeUnretainedValue()
                MainActor.assumeIsolated { waker.kick() }
            }
            guard AXObserverCreate(pid, callback, &created) == .success, let observer = created else { continue }
            let app = AXUIElementCreateApplication(pid)
            var registered = false
            for name in Self.notifications {
                let result = AXObserverAddNotification(observer, app, name as CFString, me)
                // Fall back to the scene poll while the app is unresponsive.
                if result == .cannotComplete { break }
                if result == .success { registered = true }
            }
            guard registered else { continue }
            CFRunLoopAddSource(CFRunLoopGetMain(), AXObserverGetRunLoopSource(observer), .defaultMode)
            observers[pid] = observer
        }
    }

    func kick() {
        if let waiter {
            self.waiter = nil
            waiter.continuation.resume()
        } else {
            pending = true
        }
    }

    // Returns true at the next kick, false after `milliseconds` without one.
    func wait(_ milliseconds: Int) async -> Bool {
        if pending {
            pending = false
            return true
        }
        next += 1
        let id = next
        var timedOut = false
        await withCheckedContinuation { (continuation: CheckedContinuation<Void, Never>) in
            waiter = (id, continuation)
            Task { @MainActor [weak self] in
                try? await Task.sleep(for: .milliseconds(milliseconds))
                guard let self, let waiter = self.waiter, waiter.id == id else { return }
                self.waiter = nil
                timedOut = true
                waiter.continuation.resume()
            }
        }
        return !timedOut
    }
}
