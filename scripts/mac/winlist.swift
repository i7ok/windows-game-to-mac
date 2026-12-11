// Lists on-screen windows (front to back) with owner, pid, layer and bounds. No titles, so no Screen Recording
// permission is needed. Usage: winlist [owner-substring]
import CoreGraphics
import Foundation

let filter = CommandLine.arguments.count > 1 ? CommandLine.arguments[1].lowercased() : ""
let opts: CGWindowListOption = [.optionOnScreenOnly, .excludeDesktopElements]
guard let list = CGWindowListCopyWindowInfo(opts, kCGNullWindowID) as? [[String: Any]] else { exit(1) }
var order = 0
for w in list {
    order += 1
    let owner = w[kCGWindowOwnerName as String] as? String ?? "?"
    if !filter.isEmpty && !owner.lowercased().contains(filter) { continue }
    let pid = w[kCGWindowOwnerPID as String] as? Int ?? 0
    let layer = w[kCGWindowLayer as String] as? Int ?? 0
    let num = w[kCGWindowNumber as String] as? Int ?? 0
    var rect = CGRect.zero
    if let b = w[kCGWindowBounds as String] as? NSDictionary {
        rect = CGRect(dictionaryRepresentation: b as CFDictionary) ?? .zero
    }
    print("#\(order) win \(num) pid \(pid) '\(owner)' layer \(layer) at \(Int(rect.origin.x)),\(Int(rect.origin.y)) \(Int(rect.width))x\(Int(rect.height))")
}
