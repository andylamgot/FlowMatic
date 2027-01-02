// swift-tools-version: 6.0
import PackageDescription

let package = Package(
    name: "Flowmatic",
    platforms: [
        .iOS(.v16),
        .macOS(.v13),
    ],
    products: [
        .library(name: "Flowmatic", targets: ["Flowmatic"]),
        .library(name: "FlowmaticExamples", targets: ["FlowmaticExamples"]),
        .executable(name: "Hello", targets: ["Hello"]),
        .executable(name: "Branching", targets: ["Branching"]),
        .executable(name: "BatchMapReduce", targets: ["BatchMapReduce"]),
        .executable(name: "JsonWorkflow", targets: ["JsonWorkflow"]),
        .executable(name: "OnDeviceAgent", targets: ["OnDeviceAgent"]),
    ],
    targets: [
        .target(
            name: "Flowmatic",
            swiftSettings: [
                .swiftLanguageMode(.v6),
            ]
        ),
        .target(
            name: "FlowmaticExamples",
            dependencies: ["Flowmatic"],
            swiftSettings: [
                .swiftLanguageMode(.v6),
            ]
        ),
        .executableTarget(
            name: "Hello",
            dependencies: ["FlowmaticExamples"],
            swiftSettings: [
                .swiftLanguageMode(.v6),
            ]
        ),
        .executableTarget(
            name: "Branching",
            dependencies: ["FlowmaticExamples"],
            swiftSettings: [
                .swiftLanguageMode(.v6),
            ]
        ),
        .executableTarget(
            name: "BatchMapReduce",
            dependencies: ["FlowmaticExamples"],
            swiftSettings: [
                .swiftLanguageMode(.v6),
            ]
        ),
        .executableTarget(
            name: "JsonWorkflow",
            dependencies: ["FlowmaticExamples"],
            swiftSettings: [
                .swiftLanguageMode(.v6),
            ]
        ),
        .executableTarget(
            name: "OnDeviceAgent",
            dependencies: ["FlowmaticExamples"],
            swiftSettings: [
                .swiftLanguageMode(.v6),
            ]
        ),
        .testTarget(
            name: "FlowmaticTests",
            dependencies: ["Flowmatic", "FlowmaticExamples"],
            swiftSettings: [
                .swiftLanguageMode(.v6),
            ]
        ),
    ]
)
