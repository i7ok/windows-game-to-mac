// Which window would macOS deliver a mouse event to at a point? (NSWindow.windowNumber(at:), the call Wine's Mac
// driver uses for mouse moves; it skips see-through windows.) The mouse is not moved.
// Usage: hittest X Y [X Y ...]   (screen points, top-left origin, like CGWindowList bounds)
import AppKit

let app = NSApplication.shared
app.setActivationPolicy(.prohibited)
var rawArgs = Array(CommandLine.arguments.dropFirst())
var below = 0
if rawArgs.first == "--below", rawArgs.count > 1 { below = Int(rawArgs[1]) ?? 0; rawArgs.removeFirst(2) }
let args = rawArgs.compactMap { Double($0) }
guard let screen = NSScreen.screens.first else { exit(1) }
let height = screen.frame.height
let info = (CGWindowListCopyWindowInfo([.optionOnScreenOnly], kCGNullWindowID) as? [[String: Any]]) ?? []
var i = 0
while i + 1 < args.count {
    let x = args[i], y = args[i + 1]
    let num = NSWindow.windowNumber(at: NSPoint(x: x, y: height - y), belowWindowWithWindowNumber: below)
    var desc = "?"
    if let w = info.first(where: { ($0[kCGWindowNumber as String] as? Int) == num }) {
        let owner = w[kCGWindowOwnerName as String] as? String ?? "?"
        var rect = CGRect.zero
        if let b = w[kCGWindowBounds as String] as? NSDictionary {
            rect = CGRect(dictionaryRepresentation: b as CFDictionary) ?? .zero
        }
        desc = "'\(owner)' at \(Int(rect.origin.x)),\(Int(rect.origin.y)) \(Int(rect.width))x\(Int(rect.height))"
    }
    print("point \(Int(x)),\(Int(y)) -> window \(num) \(desc)")
    i += 2
}
