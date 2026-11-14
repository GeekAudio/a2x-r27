import A2XObjCProbe

// The payload is always nil. This conformance is confined to this test module.
extension A2XMetadataNode: @retroactive @unchecked Sendable {}

typealias Element = (offset: Int, node: A2XMetadataNode?)
enum ProbeError: Error { case expected }

@main
struct TaskGroupOptionalProbe {
    static func main() async throws {
        var checks = 0
        for iteration in 0..<100 {
            try await withThrowingTaskGroup(of: Element.self) { group in
                var iterator = group.makeAsyncIterator()
                let first = try await iterator.next()
                precondition(first == nil)
                checks += 1
            }
            do {
                try await withThrowingTaskGroup(of: Element.self) { group in
                    group.addTask { throw ProbeError.expected }
                    var iterator = group.makeAsyncIterator()
                    _ = try await iterator.next()
                    preconditionFailure("throwing child lost its error")
                }
            } catch ProbeError.expected {
                checks += 1
            }
            await withTaskGroup(of: Element.self) { group in
                var iterator = group.makeAsyncIterator()
                if let value = await iterator.next() {
                    fatalError("empty iterator produced a tuple: \(value.offset), \(String(describing: value.node))")
                }
                checks += 1
            }
            await withTaskGroup(of: Element.self) { group in
                group.addTask { (iteration, nil) }
                var iterator = group.makeAsyncIterator()
                var count = 0
                while let value = await iterator.next() {
                    precondition(value.offset == iteration && value.node == nil)
                    count += 1
                }
                precondition(count == 1)
                checks += 1
            }
            await withTaskGroup(of: Element.self) { group in
                // Outer Optional.none must differ from a present tuple with a nil node.
                if let value = await group.next() {
                    fatalError("empty group produced a tuple: offset=\(value.offset), node=\(String(describing: value.node))")
                }
                checks += 1
            }
            await withTaskGroup(of: Element.self) { group in
                group.addTask { (iteration, nil) }
                var count = 0
                while let value = await group.next() {
                    precondition(value.offset == iteration && value.node == nil)
                    count += 1
                }
                precondition(count == 1)
                checks += 1
            }
        }
        print("Swift TaskGroup optional reference: \(checks) checks passed")
    }
}
