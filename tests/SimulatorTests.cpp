#include "SimulatorTests.hpp"

#include "FLIPSimulator.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

bool testParticlesBoundary(const SimConfig& cfg) {
    std::cout << "\n--- Test: Particles stay inside domain ---" << std::endl;
    SimConfig testCfg = cfg;
    testCfg.gridNX = 64;
    testCfg.gridNY = 64;
    testCfg.numSteps = 100;
    testCfg.enableOutput = false;

    FLIPSimulator sim(testCfg);
    sim.initialize();
    int initialCount = static_cast<int>(sim.particles.size());

    for (int s = 0; s < testCfg.numSteps; ++s) {
        sim.step(testCfg.dt);
    }

    float dx = testCfg.cellSize();
    float domW = testCfg.domainWidth;
    float domH = testCfg.domainHeight();
    bool allInside = true;
    bool noNaN = true;

    for (const auto& p : sim.particles) {
        float margin = dx + testCfg.particleRadius;
        if (p.x < margin || p.x > domW - margin ||
            p.y < margin || p.y > domH - margin) {
            allInside = false;
        }
        if (std::isnan(p.x) || std::isnan(p.y) || std::isnan(p.vx) || std::isnan(p.vy)) {
            noNaN = false;
        }
        if (std::isinf(p.x) || std::isinf(p.y) || std::isinf(p.vx) || std::isinf(p.vy)) {
            noNaN = false;
        }
    }

    int finalCount = static_cast<int>(sim.particles.size());
    bool countPreserved = (finalCount == initialCount);

    std::cout << "  Particle count preserved: " << (countPreserved ? "PASS" : "FAIL")
              << " (" << initialCount << " -> " << finalCount << ")" << std::endl;
    std::cout << "  All particles inside solid margin: " << (allInside ? "PASS" : "FAIL") << std::endl;
    std::cout << "  No NaN/Inf values: " << (noNaN ? "PASS" : "FAIL") << std::endl;

    return countPreserved && allInside && noNaN;
}

bool testParticleDistribution(const SimConfig& cfg) {
    std::cout << "\n--- Test: Particle distribution and volume proxy ---" << std::endl;
    SimConfig testCfg = cfg;
    testCfg.gridNX = 64;
    testCfg.gridNY = 64;
    testCfg.numSteps = 100;
    testCfg.enableOutput = false;

    FLIPSimulator sim(testCfg);
    sim.initialize();
    const int initialCount = static_cast<int>(sim.particles.size());

    auto measure = [&]() {
        std::vector<int> counts(sim.grid.cellSize(), 0);
        for (const auto& p : sim.particles) {
            int i = std::max(0, std::min(static_cast<int>(p.x / sim.grid.dx), sim.grid.NX - 1));
            int j = std::max(0, std::min(static_cast<int>(p.y / sim.grid.dx), sim.grid.NY - 1));
            ++counts[sim.grid.cellIndex(i, j)];
        }

        int occupied = 0;
        int maximum = 0;
        double sum = 0.0;
        for (int count : counts) {
            if (count > 0) {
                ++occupied;
                maximum = std::max(maximum, count);
                sum += count;
            }
        }
        double mean = occupied > 0 ? sum / occupied : 0.0;
        double variance = 0.0;
        for (int count : counts) {
            if (count > 0) {
                double delta = count - mean;
                variance += delta * delta;
            }
        }
        double coefficientOfVariation = occupied > 0 && mean > 0.0
            ? std::sqrt(variance / occupied) / mean : 0.0;
        return std::array<double, 4>{static_cast<double>(occupied), mean,
                                     static_cast<double>(maximum), coefficientOfVariation};
    };

    const auto initial = measure();
    for (int s = 0; s < testCfg.numSteps; ++s) {
        sim.step(testCfg.dt);
    }
    const auto final = measure();

    std::cout << "  Occupied cells: " << initial[0] << " -> " << final[0] << std::endl;
    std::cout << "  Mean particles/occupied cell: " << initial[1] << " -> " << final[1] << std::endl;
    std::cout << "  Maximum particles/cell: " << initial[2] << " -> " << final[2] << std::endl;
    std::cout << "  Occupancy CV: " << initial[3] << " -> " << final[3] << std::endl;

    bool finite = true;
    for (double value : final) finite = finite && std::isfinite(value);
    sim.particleToGrid();
    // Bilinear deposition must preserve one unit of weight per particle in each component.
    const auto totalWeight = [](const std::vector<float>& weights) {
        double sum = 0.0;
        for (float weight : weights) sum += weight;
        return sum;
    };
    const double weightTolerance = initialCount * 1.0e-5;
    const bool weightsPreserved = std::fabs(totalWeight(sim.grid.uWeight) - initialCount) <= weightTolerance &&
                                  std::fabs(totalWeight(sim.grid.vWeight) - initialCount) <= weightTolerance;
    const bool damBreakValid = finite && initialCount == static_cast<int>(sim.particles.size()) &&
                               final[0] > 0.0 && weightsPreserved;

    // With gravity disabled, the initial fluid at rest must keep its distribution.
    testCfg.gravity = 0.0f;
    FLIPSimulator atRest(testCfg);
    atRest.initialize();
    const auto originalParticles = atRest.particles;
    for (int step = 0; step < 10; ++step) {
        atRest.step(testCfg.dt);
    }
    const bool remainsAtRest = atRest.particles.size() == originalParticles.size() &&
        std::equal(atRest.particles.begin(), atRest.particles.end(), originalParticles.begin(),
            [](const Particle& actual, const Particle& original) {
                constexpr float tolerance = 1.0e-6f;
                return std::fabs(actual.x - original.x) <= tolerance &&
                       std::fabs(actual.y - original.y) <= tolerance &&
                       std::fabs(actual.vx) <= tolerance && std::fabs(actual.vy) <= tolerance;
            });
    std::cout << "  P2G weight conserved for both velocity components: "
              << (weightsPreserved ? "PASS" : "FAIL") << std::endl;
    std::cout << "  Particle count and occupancy remain valid: "
              << (damBreakValid ? "PASS" : "FAIL") << std::endl;
    std::cout << "  Fluid at rest preserves particle positions and zero velocities: "
              << (remainsAtRest ? "PASS" : "FAIL") << std::endl;
    return damBreakValid && remainsAtRest;
}

bool testResolutionStability(const SimConfig& cfg) {
    std::cout << "\n--- Test: Multi-resolution numerical stability ---" << std::endl;
    bool passed = true;
    for (int resolution : {32, 64, 128}) {
        SimConfig testCfg = cfg;
        testCfg.gridNX = resolution;
        testCfg.gridNY = resolution;
        testCfg.numSteps = 30;
        testCfg.enableOutput = false;

        FLIPSimulator sim(testCfg);
        sim.initialize();
        const int initialCount = static_cast<int>(sim.particles.size());
        float peakAfter = 0.0f;
        for (int s = 0; s < testCfg.numSteps; ++s) {
            sim.step(testCfg.dt);
            peakAfter = std::max(peakAfter, sim.divAfterProjection);
        }

        bool finite = std::isfinite(peakAfter);
        bool countPreserved = initialCount == static_cast<int>(sim.particles.size());
        bool inside = true;
        float margin = testCfg.cellSize() + testCfg.particleRadius;
        for (const auto& p : sim.particles) {
            inside = inside && p.x >= margin && p.x <= testCfg.domainWidth - margin &&
                     p.y >= margin && p.y <= testCfg.domainHeight() - margin;
        }
        bool resolutionPassed = finite && countPreserved && inside;
        passed = passed && resolutionPassed;
        std::cout << "  " << resolution << "x" << resolution
                  << ": peak divAfter=" << peakAfter
                  << ", count=" << (countPreserved ? "PASS" : "FAIL")
                  << ", boundary=" << (inside ? "PASS" : "FAIL") << std::endl;
    }
    return passed;
}

bool testOutputFrameLifecycle(const SimConfig& cfg) {
    std::cout << "\n--- Test: Output frame lifecycle ---" << std::endl;
    namespace fs = std::filesystem;
    SimConfig testCfg = cfg;
    testCfg.gridNX = 16;
    testCfg.gridNY = 16;
    testCfg.numSteps = 8;
    testCfg.outputInterval = 2;
    testCfg.outputDir = "test_output_frames";
    testCfg.enableOutput = true;

    fs::create_directories(testCfg.outputDir);
    std::ofstream stale(testCfg.outputDir + "/particles_99999.csv");
    stale << "x,y,vx,vy\n";
    stale.close();

    FLIPSimulator sim(testCfg);
    sim.initialize();
    sim.run();

    int frameCount = 0;
    for (const fs::directory_entry& entry : fs::directory_iterator(testCfg.outputDir)) {
        const std::string name = entry.path().filename().string();
        if (entry.is_regular_file() && name.rfind("particles_", 0) == 0 &&
            entry.path().extension() == ".csv") {
            ++frameCount;
        }
    }
    fs::remove_all(testCfg.outputDir);

    const int expectedFrames = 5; // steps 0, 2, 4, 6, and the final step 7
    bool passed = frameCount == expectedFrames;
    std::cout << "  Frames: " << frameCount << " (expected " << expectedFrames << "): "
              << (passed ? "PASS" : "FAIL") << std::endl;
    return passed;
}

bool testGravity(const SimConfig& cfg) {
    std::cout << "\n--- Test: Gravity moves water downward ---" << std::endl;
    SimConfig testCfg = cfg;
    testCfg.gridNX = 32;
    testCfg.gridNY = 32;
    testCfg.numSteps = 50;
    testCfg.enableOutput = false;
    testCfg.damBottom = 0.3f;
    testCfg.damTop = 0.7f;
    testCfg.damLeft = 0.3f;
    testCfg.damRight = 0.7f;

    FLIPSimulator sim(testCfg);
    sim.initialize();

    // Compute initial center of mass
    float initialComy = 0.0f;
    for (const auto& p : sim.particles) {
        initialComy += p.y;
    }
    initialComy /= static_cast<float>(sim.particles.size());

    for (int s = 0; s < testCfg.numSteps; ++s) {
        sim.step(testCfg.dt);
    }

    float finalComy = 0.0f;
    for (const auto& p : sim.particles) {
        finalComy += p.y;
    }
    finalComy /= static_cast<float>(sim.particles.size());

    bool moved_down = (finalComy < initialComy);
    std::cout << "  Initial CoM_y: " << initialComy << std::endl;
    std::cout << "  Final CoM_y:   " << finalComy << std::endl;
    std::cout << "  Water moved downward: " << (moved_down ? "PASS" : "FAIL") << std::endl;

    return moved_down;
}

bool testDivergenceReduction(const SimConfig& cfg) {
    std::cout << "\n--- Test: Pressure reduces divergence ---" << std::endl;
    SimConfig testCfg = cfg;
    testCfg.gridNX = 64;
    testCfg.gridNY = 64;
    testCfg.numSteps = 10;
    testCfg.enableOutput = false;

    FLIPSimulator sim(testCfg);
    sim.initialize();

    bool allReduced = true;
    for (int s = 0; s < testCfg.numSteps; ++s) {
        sim.step(testCfg.dt);
        // After step 0 (which may start from zero divergence), check later steps
        if (s > 0 && sim.divBeforeProjection > 1e-6f) {
            if (sim.divAfterProjection >= sim.divBeforeProjection) {
                std::cout << "  Step " << s << ": divergence NOT reduced ("
                          << sim.divBeforeProjection << " -> " << sim.divAfterProjection << ")" << std::endl;
                allReduced = false;
            }
        }
    }

    std::cout << "  Last step: divBefore=" << sim.divBeforeProjection
              << " divAfter=" << sim.divAfterProjection << std::endl;
    std::cout << "  Pressure iterations: " << sim.pressureSolver.lastIterations
              << ", pressure delta=" << sim.pressureSolver.lastPressureDelta
              << ", Poisson residual=" << sim.pressureSolver.lastResidual
              << " (ratio=" << sim.pressureSolver.residualRatio << ")" << std::endl;
    std::cout << "  Pressure reduces divergence: " << (allReduced ? "PASS" : "FAIL") << std::endl;

    return allReduced;
}

bool testDeterminism(const SimConfig& cfg) {
    std::cout << "\n--- Test: Deterministic results ---" << std::endl;
    SimConfig testCfg = cfg;
    testCfg.gridNX = 32;
    testCfg.gridNY = 32;
    testCfg.numSteps = 20;
    testCfg.enableOutput = false;

    // Run 1
    FLIPSimulator sim1(testCfg);
    sim1.initialize();
    for (int s = 0; s < testCfg.numSteps; ++s) sim1.step(testCfg.dt);

    // Run 2
    FLIPSimulator sim2(testCfg);
    sim2.initialize();
    for (int s = 0; s < testCfg.numSteps; ++s) sim2.step(testCfg.dt);

    bool identical = (sim1.particles.size() == sim2.particles.size());
    if (identical) {
        for (size_t i = 0; i < sim1.particles.size(); ++i) {
            if (sim1.particles[i].x != sim2.particles[i].x ||
                sim1.particles[i].y != sim2.particles[i].y ||
                sim1.particles[i].vx != sim2.particles[i].vx ||
                sim1.particles[i].vy != sim2.particles[i].vy) {
                identical = false;
                break;
            }
        }
    }

    std::cout << "  Results identical across runs: " << (identical ? "PASS" : "FAIL") << std::endl;
    return identical;
}

bool testSolidBoundaryVelocities(const SimConfig& cfg) {
    std::cout << "\n--- Test: Solid boundary normal velocities ---" << std::endl;
    SimConfig testCfg = cfg;
    testCfg.gridNX = 32;
    testCfg.gridNY = 32;
    testCfg.numSteps = 20;
    testCfg.enableOutput = false;

    FLIPSimulator sim(testCfg);
    sim.initialize();
    for (int s = 0; s < testCfg.numSteps; ++s) {
        sim.step(testCfg.dt);
    }

    bool boundaryZero = true;
    for (int j = 0; j < sim.grid.NY; ++j) {
        boundaryZero = boundaryZero && sim.grid.u[sim.grid.uIndex(0, j)] == 0.0f;
        boundaryZero = boundaryZero && sim.grid.u[sim.grid.uIndex(sim.grid.NX, j)] == 0.0f;
    }
    for (int i = 0; i < sim.grid.NX; ++i) {
        boundaryZero = boundaryZero && sim.grid.v[sim.grid.vIndex(i, 0)] == 0.0f;
        boundaryZero = boundaryZero && sim.grid.v[sim.grid.vIndex(i, sim.grid.NY)] == 0.0f;
    }

    std::cout << "  Solid boundary normals are zero: "
              << (boundaryZero ? "PASS" : "FAIL") << std::endl;
    return boundaryZero;
}

bool testPICFLIPBlending(const SimConfig& cfg) {
    std::cout << "\n--- Test: PIC/FLIP blending values ---" << std::endl;
    bool allOk = true;
    for (float alpha : {0.0f, 0.5f, 0.95f, 1.0f}) {
        SimConfig testCfg = cfg;
        testCfg.gridNX = 32;
        testCfg.gridNY = 32;
        testCfg.flipAlpha = alpha;
        FLIPSimulator sim(testCfg);

        // Uniform fields have the same interpolated value anywhere inside the grid.
        std::fill(sim.grid.u.begin(), sim.grid.u.end(), 4.0f);
        std::fill(sim.grid.v.begin(), sim.grid.v.end(), -2.0f);
        std::fill(sim.grid.uPrev.begin(), sim.grid.uPrev.end(), 1.0f);
        std::fill(sim.grid.vPrev.begin(), sim.grid.vPrev.end(), -1.0f);
        sim.particles = {{2.1875f, 1.5625f, 3.0f, 5.0f}};
        sim.gridToParticle();

        // PIC takes (4, -2), FLIP adds (3, -1) to the incoming (3, 5).
        const Particle& particle = sim.particles.front();
        const float expectedX = (1.0f - alpha) * 4.0f + alpha * 6.0f;
        const float expectedY = (1.0f - alpha) * -2.0f + alpha * 4.0f;
        const bool pass = std::fabs(particle.vx - expectedX) < 1.0e-6f &&
                          std::fabs(particle.vy - expectedY) < 1.0e-6f;
        std::cout << "  alpha=" << alpha << ": " << (pass ? "PASS" : "FAIL") << std::endl;
        allOk = allOk && pass;
    }
    return allOk;
}

bool testPressureSolverSmallGrid() {
    std::cout << "\n--- Test: Pressure solver on small grid ---" << std::endl;
    Grid grid(6, 6, 1.0f);
    std::fill(grid.cellType.begin(), grid.cellType.end(), CellType::AIR);
    const int cell = grid.cellIndex(3, 3);
    grid.cellType[cell] = CellType::FLUID;
    grid.u[grid.uIndex(4, 3)] = 1.0f;

    // One fluid cell has four zero-pressure air neighbors and divergence 1.
    const float dt = 1.0f / 60.0f;
    const float density = 1000.0f;
    const float expected = -density / (4.0f * dt);
    PressureSolver solver(200, density);
    solver.solve(grid, dt);
    solver.computeDivergence(grid);

    const float divAfter = solver.computeMaxDivergence(grid);
    const float error = std::fabs(grid.pressure[cell] - expected);
    const bool pass = error <= std::fabs(expected) * 1.0e-6f &&
                      divAfter <= 1.0e-6f && solver.residualRatio <= 1.0e-6f &&
                      solver.lastConverged;
    std::cout << "  Pressure error: " << error << ", divergence: " << divAfter
              << ", residual ratio: " << solver.residualRatio << std::endl;
    std::cout << "  Analytic pressure and divergence: " << (pass ? "PASS" : "FAIL") << std::endl;
    return pass;
}

bool testConfigurationValidation() {
    std::cout << "\n--- Test: Configuration validation ---" << std::endl;
    SimConfig invalid;
    invalid.gridNX = 2;

    std::string error;
    bool rejectedByValidator = !invalid.validate(error) && !error.empty();
    bool rejectedBySimulator = false;
    try {
        FLIPSimulator sim(invalid);
    } catch (const std::invalid_argument&) {
        rejectedBySimulator = true;
    }

    bool passed = rejectedByValidator && rejectedBySimulator;
    std::cout << "  Invalid configuration rejected: "
              << (passed ? "PASS" : "FAIL") << std::endl;
    return passed;
}

} // namespace

int runTests() {
    std::cout << "========================================" << std::endl;
    std::cout << "   FLIP Simulator Correctness Tests" << std::endl;
    std::cout << "========================================" << std::endl;

    SimConfig baseCfg;
    int passed = 0, total = 0;

    auto check = [&](bool result) { total++; if (result) passed++; };

    check(testParticlesBoundary(baseCfg));
    check(testParticleDistribution(baseCfg));
    check(testGravity(baseCfg));
    check(testDivergenceReduction(baseCfg));
    check(testSolidBoundaryVelocities(baseCfg));
    check(testResolutionStability(baseCfg));
    check(testDeterminism(baseCfg));
    check(testPICFLIPBlending(baseCfg));
    check(testPressureSolverSmallGrid());
    check(testConfigurationValidation());
    check(testOutputFrameLifecycle(baseCfg));

    std::cout << "\n========================================" << std::endl;
    std::cout << "  Results: " << passed << "/" << total << " tests passed" << std::endl;
    std::cout << "========================================" << std::endl;

    return (passed == total) ? 0 : 1;
}
