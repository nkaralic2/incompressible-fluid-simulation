# Performance and Memory Analysis

> Historijski zapis. Aktuelni postupak i rezultati su u [dokumentaciji projekta](../README.md).

The simulator has sequential, SIMD, OpenMP and combined benchmark builds. Benchmark timings are collected with `std::chrono::steady_clock` and are exported to `benchmarks/`.

## Memory model

The main grid storage is contiguous:

- `u`, `uPrev`, `uWeight`: `3 * (NX + 1) * NY` floats
- `v`, `vPrev`, `vWeight`: `3 * NX * (NY + 1)` floats
- pressure buffers and divergence: `4 * NX * NY` floats
- cell types: `NX * NY` bytes
- particles: `4` floats per particle

The approximate grid memory is therefore:

```text
4 * (3*(NX+1)*NY + 3*NX*(NY+1) + 4*NX*NY) + NX*NY bytes
```

This excludes allocator overhead and temporary I/O buffers. The pressure solver uses its existing double buffers and does not allocate inside the Jacobi loop. Velocity extrapolation updates the existing arrays in place.

Approximate field plus particle storage for the standard benchmark sizes:

| Grid | Particles | Estimated storage |
|---|---:|---:|
| 64x64 | 3,225 | 216 KiB |
| 128x128 | 13,137 | 864 KiB |
| 256x256 | 53,504 | 3.38 MiB |

These are lower-bound estimates for the simulation arrays; the process working set will be larger because of the executable, C++ runtime, vector capacity, and operating-system allocations.

## Current benchmark baseline

The benchmark command is:

```powershell
.\build\fluid_sim.exe --benchmark
```

It writes one per-step CSV per grid and appends aggregate rows to `benchmarks/benchmark_summary.csv`. The [final evaluation](../rezultati.md) records the reference benchmark separately for each build and machine.

The naive build spent most of its CPU time in the pressure solver. The optimized build iterates over the active fluid cells and checks convergence periodically. On the 128×128 reference grid, Jacobi runs on one thread. OpenMP distributes grid-to-particle transfer and advection, and the SIMD builds vectorize several solver and transfer loops. Particle-to-grid accumulation stays serial.

## Recommended comparison procedure

1. Configure and build a Release binary.
2. Run the benchmark on an otherwise idle machine.
3. Repeat each resolution at least three times.
4. Compare total time, average step time, and stage percentages from the CSV files.
5. Record compiler version, CMake version, grid size, particle count, pressure iterations, tolerance, and operating system.

For memory profiling, use Windows Task Manager or a process profiler while running a fixed configuration. Compare peak working-set memory against the formula above and record the result with the benchmark CSV.
