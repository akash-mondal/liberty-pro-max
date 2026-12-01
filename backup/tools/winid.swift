// winid <process name> [pid]: the window id of the process's largest normal window (of that pid if given).
import CoreGraphics
let args = CommandLine.arguments
let name = args.count > 1 ? args[1] : ""
let pid = args.count > 2 ? Int(args[2]) : nil
let list = CGWindowListCopyWindowInfo([.optionAll], kCGNullWindowID) as? [[String: Any]] ?? []
let mine = list.filter {
  ($0[kCGWindowOwnerName as String] as? String) == name && ($0[kCGWindowLayer as String] as? Int) == 0 &&
    (pid == nil || ($0[kCGWindowOwnerPID as String] as? Int) == pid)
}
func area(_ w: [String: Any]) -> CGFloat { let r = w[kCGWindowBounds as String] as? [String: CGFloat] ?? [:]; return (r["Width"] ?? 0) * (r["Height"] ?? 0) }
if let w = mine.max(by: { area($0) < area($1) }), let id = w[kCGWindowNumber as String] as? Int { print(id) } else { exit(1) }
