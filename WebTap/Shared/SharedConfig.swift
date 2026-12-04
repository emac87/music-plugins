import Foundation

/// Things the plugin and the broadcast extension both need to agree on.
enum WebTapShared {
    static let appGroup = "group.com.evanmcintosh.webtap"

    /// Opens the broadcast pipe both sides share. Nil if the shared folder is not available.
    static func openBroadcastPipe() -> OpaquePointer? {
        guard let folder = FileManager.default.containerURL(forSecurityApplicationGroupIdentifier: appGroup) else { return nil }
        let path = folder.appendingPathComponent("broadcast.pipe").path
        return path.withCString { sharedtap_open($0) }
    }
}
