import Foundation
import CoreGraphics
for w in CGWindowListCopyWindowInfo([.optionOnScreenOnly,.excludeDesktopElements],0) as? [[String:Any]] ?? [] {
    if w[kCGWindowName as String] as? String == CommandLine.arguments[1] { print(w[kCGWindowNumber as String]!) }
}
