#include "BenchmarkRunner.hpp"

#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <vector>

Benchmark runBenchmarked(SimConfig& cfg) {
    FLIPSimulator sim(cfg);
    sim.initialize();
    sim.collectDiagnostics = false;

    Benchmark bench;
    bench.gridNX = cfg.gridNX;
    bench.gridNY = cfg.gridNY;
    bench.numParticles = static_cast<int>(sim.particles.size());
    bench.numSteps = cfg.numSteps;
    bench.pressureIterations = cfg.pressureIterations;
    bench.flipAlpha = cfg.flipAlpha;
    bench.reserve(cfg.numSteps);

    for (int s = 0; s < cfg.numSteps; ++s) {
        sim.currentStep = s;
        StepTiming timing;

        auto t0 = Benchmark::now();

        // P2G
        auto tP2G_start = Benchmark::now();
        sim.particleToGrid();
        sim.updateCellTypes();
        sim.extrapolateVelocities();
        sim.savePreviousVelocities();
        auto tP2G_end = Benchmark::now();
        timing.particleToGrid_ms = Benchmark::elapsedMs(tP2G_start, tP2G_end);

        // Gravity
        auto tGrav_start = Benchmark::now();
        sim.applyGravity(cfg.dt);
        sim.applyBoundaryConditions();
        auto tGrav_end = Benchmark::now();
        timing.applyGravity_ms = Benchmark::elapsedMs(tGrav_start, tGrav_end);

        // Pressure
        auto tPress_start = Benchmark::now();
        sim.solvePressure(cfg.dt);
        sim.applyBoundaryConditions();
        auto tPress_end = Benchmark::now();
        timing.pressureSolve_ms = Benchmark::elapsedMs(tPress_start, tPress_end);

        // G2P
        auto tG2P_start = Benchmark::now();
        sim.gridToParticle();
        auto tG2P_end = Benchmark::now();
        timing.gridToParticle_ms = Benchmark::elapsedMs(tG2P_start, tG2P_end);

        // Advection + Collision
        auto tAdv_start = Benchmark::now();
        sim.updateParticlePositions(cfg.dt);
        sim.handleCollisions();
        auto tAdv_end = Benchmark::now();
        timing.advection_ms = Benchmark::elapsedMs(tAdv_start, tAdv_end);

        auto t1 = Benchmark::now();
        timing.total_ms = Benchmark::elapsedMs(t0, t1);

        bench.addStepTiming(timing);

        // Progress (don't print too often for benchmarks)
        if ((s + 1) % 100 == 0 || s == 0 || s == cfg.numSteps - 1) {
            std::cout << "[Step " << (s + 1) << "/" << cfg.numSteps
                      << "]" << std::endl;
        }
    }

    bench.computeTotals();
    return bench;
}

int runBenchmarks() {
    std::cout << "========================================" << std::endl;
    std::cout << "   FLIP Simulator Benchmark Suite" << std::endl;
    std::cout << "========================================" << std::endl;

    struct BenchConfig {
        int nx, ny, steps;
        std::string label;
    };

    std::vector<BenchConfig> configs = {
        {64,  64,  500, "64x64"},
        {128, 128, 500, "128x128"},
        {256, 256, 500, "256x256"},
    };

    for (const auto& bc : configs) {
        std::cout << "\n--- Benchmark: " << bc.label << " ---" << std::endl;

        SimConfig cfg;
        cfg.gridNX = bc.nx;
        cfg.gridNY = bc.ny;
        cfg.numSteps = bc.steps;
        cfg.enableOutput = false;

        Benchmark bench = runBenchmarked(cfg);
        bench.printSummary();
        bench.exportCSV("benchmarks/bench_" + bc.label + ".csv");
        bench.exportSummaryCSV("benchmarks/benchmark_summary.csv");
    }

    return 0;
}

int runPressureStudy(const std::filesystem::path& path) {
    if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path);
    if (!out) {
        std::cerr << "Cannot write the pressure study to " << path << std::endl;
        return 2;
    }
    out << "step,nx,ny,seed,iteration_limit,iterations,converged,tolerance,"
           "max_div_before,max_div_after,mean_div_before,mean_div_after,"
           "max_poisson_residual,initial_residual,residual_ratio,max_pressure_delta\n"
        << std::setprecision(std::numeric_limits<float>::max_digits10);
    const SimConfig cfg = referenceConfig();
    FLIPSimulator sim(cfg);
    sim.initialize();
    sim.collectDiagnostics = false;
    for (int step = 1; step <= cfg.numSteps; ++step) {
        if (step == 1 || step == 80 || step == cfg.numSteps) {
            FLIPSimulator input = sim;
            input.particleToGrid();
            input.updateCellTypes();
            input.extrapolateVelocities();
            input.applyGravity(cfg.dt);
            input.applyBoundaryConditions();
            input.pressureSolver.computeDivergence(input.grid);
            const float maxBefore = input.pressureSolver.computeMaxDivergence(input.grid);
            const float meanBefore = input.pressureSolver.computeAvgDivergence(input.grid);

            for (int cap : {100, 200, 400}) {
                // Each solve receives the same state immediately before pressure projection.
                FLIPSimulator snapshot = input;
                auto& solver = snapshot.pressureSolver;
                solver.maxIterations = cap;
                solver.solve(snapshot.grid, cfg.dt);
                snapshot.applyBoundaryConditions();
                solver.computeDivergence(snapshot.grid);
                out << step << ',' << cfg.gridNX << ',' << cfg.gridNY << ',' << cfg.seed << ','
                    << cap << ',' << solver.lastIterations << ',' << solver.lastConverged << ','
                    << solver.tolerance << ',' << maxBefore << ','
                    << solver.computeMaxDivergence(snapshot.grid) << ',' << meanBefore << ','
                    << solver.computeAvgDivergence(snapshot.grid) << ',' << solver.lastResidual << ','
                    << solver.initialResidual << ',' << solver.residualRatio << ','
                    << solver.lastPressureDelta << '\n';
            }
        }
        sim.currentStep = step - 1;
        sim.step(cfg.dt);
    }
    out.close();
    return out ? 0 : 2;
}
