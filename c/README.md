# Flowmatic C

Portable C11 library for the Flowmatic workflow runtime. This is the off-chain runtime for servers, desktops, mobile, and embedded devices.

```bash
cmake -S . -B build -DFLOWMATIC_WITH_THREADS=ON
cmake --build build
./build/flowmatic_tests
./build/flowmatic_hello
./build/flowmatic_branching
./build/flowmatic_json_workflow
```

Optional SignaAI stamp and escrow nodes live in `signaai/` and stay off unless `-DFLOWMATIC_WITH_SIGNAAI=ON`. See [SignaAI (C)](https://andylamgot.github.io/FlowMatic/signaai-c/).

See the docs page [C](https://andylamgot.github.io/FlowMatic/c/).
