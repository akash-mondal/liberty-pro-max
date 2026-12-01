// Installs Radio Restoration exactly as the Builder does (its RadioRestoration.swift).
// usage: radiotool <data1.dat> <Catalog.json> [--precut-only] [--no-beta] [--shared]
import Foundation

struct Failure: LocalizedError {
  let message: String
  init(_ message: String) { self.message = message }
  var errorDescription: String? { message }
}

let args = CommandLine.arguments
guard args.count >= 3 else { print("usage: radiotool data1.dat Catalog.json [--precut-only] [--no-beta] [--shared]"); exit(2) }
var options = RadioOptions()
options.postCut = !args.contains("--precut-only")
options.beta = !args.contains("--no-beta")
options.split = !args.contains("--shared")
let sem = DispatchSemaphore(value: 0)
var status: Int32 = 0
Task {
  do {
    let request = RadioRequest(input: try RadioInput(URL(fileURLWithPath: args[1])), options: options)
    print("presets:", options.presets.joined(separator: ", "))
    let prepared = try await PreparedRadio.prepare(request, in: PreparedRadio.modsFolder,
                                                   catalog: URL(fileURLWithPath: args[2]))
    print("installed:", try prepared.install().path)
    print("EpisodeRadioOwn should be", options.split)
  } catch {
    print("error:", error.localizedDescription); status = 1
  }
  sem.signal()
}
sem.wait()
exit(status)
