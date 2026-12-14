/**
 * @file Benchmark.cpp
 * @brief Implementation of performance measurement and CSV export.
 */

#include "Benchmark.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <fstream>
#include <iomanip>
#include <numeric>

#ifdef _OPENMP
#include <omp.h>
#endif

void Benchmark::reserve(int steps) {
    stepTimings.reserve(steps);
}

void Benchmark::addStepTiming(const StepTiming& t) {
    stepTimings.push_back(t);
}

void Benchmark::computeTotals() {
    totalP2G_ms       = 0.0;
    totalGravity_ms   = 0.0;
    totalPressure_ms  = 0.0;
    totalG2P_ms       = 0.0;
    totalAdvection_ms = 0.0;
    totalSimTime_ms   = 0.0;

    for (const auto& t : stepTimings) {
        totalP2G_ms       += t.particleToGrid_ms;
        totalGravity_ms   += t.applyGravity_ms;
        totalPressure_ms  += t.pressureSolve_ms;
        totalG2P_ms       += t.gridToParticle_ms;
        totalAdvection_ms += t.advection_ms;
        totalSimTime_ms   += t.total_ms;
    }
}

void Benchmark::printSummary() const {
    std::cout << "\n========== BENCHMARK SUMMARY ==========" << std::endl;
    std::cout << "Grid:               " << gridNX << " x " << gridNY << std::endl;
    std::cout << "Particles:          " << numParticles << std::endl;
    std::cout << "Timesteps:          " << numSteps << std::endl;
    std::cout << "Pressure iters:     " << pressureIterations << std::endl;
    std::cout << "FLIP alpha:         " << flipAlpha << std::endl;
    std::cout << std::fixed << std::setprecision(2);
    std::cout << "---------------------------------------" << std::endl;
    std::cout << "Total simulation:   " << totalSimTime_ms << " ms" << std::endl;
    std::cout << "  Particle-to-Grid: " << totalP2G_ms << " ms ("
              << (totalSimTime_ms > 0 ? 100.0 * totalP2G_ms / totalSimTime_ms : 0) << "%)" << std::endl;
    std::cout << "  Gravity:          " << totalGravity_ms << " ms ("
              << (totalSimTime_ms > 0 ? 100.0 * totalGravity_ms / totalSimTime_ms : 0) << "%)" << std::endl;
    std::cout << "  Pressure solve:   " << totalPressure_ms << " ms ("
              << (totalSimTime_ms > 0 ? 100.0 * totalPressure_ms / totalSimTime_ms : 0) << "%)" << std::endl;
    std::cout << "  Grid-to-Particle: " << totalG2P_ms << " ms ("
              << (totalSimTime_ms > 0 ? 100.0 * totalG2P_ms / totalSimTime_ms : 0) << "%)" << std::endl;
    std::cout << "  Advection+Coll:   " << totalAdvection_ms << " ms ("
              << (totalSimTime_ms > 0 ? 100.0 * totalAdvection_ms / totalSimTime_ms : 0) << "%)" << std::endl;
    std::cout << "---------------------------------------" << std::endl;
    double avgStep = (numSteps > 0) ? totalSimTime_ms / numSteps : 0;
    std::cout << "Avg step time:      " << avgStep << " ms" << std::endl;
    std::cout << "Avg FPS:            " << (avgStep > 0 ? 1000.0 / avgStep : 0) << std::endl;
    std::cout << "========================================" << std::endl;
}

void Benchmark::exportCSV(const std::string& filename) const {
    std::ofstream file(filename);
    if (!file.is_open()) {
        std::cerr << "[Benchmark] Could not open " << filename << " for writing." << std::endl;
        return;
    }

    file << "step,total_ms,p2g_ms,gravity_ms,pressure_ms,g2p_ms,advection_ms\n";
    file << std::fixed << std::setprecision(4);
    for (size_t i = 0; i < stepTimings.size(); ++i) {
        const auto& t = stepTimings[i];
        file << i << ","
             << t.total_ms << ","
             << t.particleToGrid_ms << ","
             << t.applyGravity_ms << ","
             << t.pressureSolve_ms << ","
             << t.gridToParticle_ms << ","
             << t.advection_ms << "\n";
    }
    std::cout << "[Benchmark] Per-step timings written to " << filename << std::endl;
}

void Benchmark::exportSummaryCSV(const std::string& filename) const {
    // Check if file exists (to decide whether to write header)
    bool writeHeader = true;
    {
        std::ifstream check(filename);
        if (check.good()) {
            writeHeader = false;
        }
    }

    std::ofstream file(filename, std::ios::app);
    if (!file.is_open()) {
        std::cerr << "[Benchmark] Could not open " << filename << " for writing." << std::endl;
        return;
    }

    if (writeHeader) {
        file << "grid_nx,grid_ny,particles,steps,pressure_iters,flip_alpha,"
             << "total_ms,p2g_ms,gravity_ms,pressure_ms,g2p_ms,advection_ms,avg_step_ms\n";
    }

    double avgStep = (numSteps > 0) ? totalSimTime_ms / numSteps : 0;
    file << std::fixed << std::setprecision(4);
    file << gridNX << "," << gridNY << ","
         << numParticles << "," << numSteps << ","
         << pressureIterations << "," << flipAlpha << ","
         << totalSimTime_ms << ","
         << totalP2G_ms << ","
         << totalGravity_ms << ","
         << totalPressure_ms << ","
         << totalG2P_ms << ","
         << totalAdvection_ms << ","
         << avgStep << "\n";

    std::cout << "[Benchmark] Summary appended to " << filename << std::endl;
}

// ============================================================================
// Reference benchmark
// ============================================================================

namespace {

struct ControlNumbers {
    double meanX         = 0.0;
    double meanY         = 0.0;
    double kineticEnergy = 0.0;
};

/// Mean particle position and total kinetic energy (0.5 * m * |v|^2 summed
/// over all particles; m = rho * dx^2 / particlesPerCell, i.e. 2D, unit depth).
ControlNumbers computeControlNumbers(const FLIPSimulator& sim) {
    const SimConfig& cfg = sim.config;
    const double dx = cfg.cellSize();
    const double particleMass = cfg.density * dx * dx / cfg.particlesPerCell;

    double sumX = 0.0;
    double sumY = 0.0;
    double kinetic = 0.0;
    for (const Particle& p : sim.particles) {
        sumX += p.x;
        sumY += p.y;
        kinetic += 0.5 * particleMass *
                   (static_cast<double>(p.vx) * p.vx + static_cast<double>(p.vy) * p.vy);
    }

    const double n = sim.particles.empty() ? 1.0 : static_cast<double>(sim.particles.size());
    ControlNumbers control;
    control.meanX = sumX / n;
    control.meanY = sumY / n;
    control.kineticEnergy = kinetic;
    return control;
}

bool closeEnough(double a, double b) {
    return std::fabs(a - b) <= 1.0e-9 * std::max(1.0, std::fabs(b));
}

double median(std::vector<double> values) {
    std::sort(values.begin(), values.end());
    const size_t n = values.size();
    return (n % 2 == 1) ? values[n / 2] : 0.5 * (values[n / 2 - 1] + values[n / 2]);
}

} // namespace

SimConfig referenceConfig() {
    // Every parameter that influences the result is set explicitly, so a change
    // of the defaults in SimConfig can never silently change the baseline.
    SimConfig cfg;
    cfg.gridNX             = 128;
    cfg.gridNY             = 128;
    cfg.domainWidth        = 4.0f;
    cfg.particlesPerCell   = 4;
    cfg.particleRadius     = 0.01f;
    cfg.damLeft            = 0.0f;
    cfg.damRight           = 0.35f;
    cfg.damBottom          = 0.0f;
    cfg.damTop             = 0.6f;
    cfg.gravity            = -9.81f;
    cfg.density            = 1000.0f;
    cfg.dt                 = 1.0f / 60.0f;
    cfg.flipAlpha          = 0.95f;
    cfg.pressureIterations = 100;
    cfg.pressureTolerance  = 1.0e-4f;
    cfg.numSteps           = 200;
    cfg.seed               = 42;
    cfg.enableOutput       = false;   // no file output
    cfg.outputInterval     = 0;
    return cfg;
}

int benchmarkThreadCount() {
#ifdef _OPENMP
#ifdef FLUID_SCHEDULING
    omp_sched_t kind;
    int chunk;
    omp_get_schedule(&kind, &chunk);
    // GCC may set the high bit for the monotonic modifier.
    const unsigned base = static_cast<unsigned>(kind) & 0x7fffffffu;
    const char* policy = base == omp_sched_static ? "static" :
                         base == omp_sched_dynamic ? "dynamic" :
                         base == omp_sched_guided ? "guided" :
                         base == omp_sched_auto ? "auto" : "unknown";
    std::cout << "Schedule: " << policy << " " << chunk
              << " dynamic=" << omp_get_dynamic() << '\n';
#endif
    int threads = 1;
    if (omp_get_max_threads() > 1) {
        #pragma omp parallel
        {
            #pragma omp single
            threads = omp_get_num_threads();
        }
    }
    return threads;
#else
    return 1;
#endif
}

ReferenceResult runReferenceBenchmark(const std::string& version, int repeats,
                                      const SimConfig& cfg, bool measurePhases) {
    repeats = std::max(1, repeats);

    ReferenceResult result;
    result.version = version;
    result.threads = benchmarkThreadCount();
    result.gridNX  = cfg.gridNX;
    result.gridNY  = cfg.gridNY;
    result.steps   = cfg.numSteps;
    result.repeats = repeats;
    result.seed    = cfg.seed;

    auto& runTimes = result.repeatTimes_ms;
    runTimes.reserve(static_cast<size_t>(repeats));
    if (measurePhases) result.phaseTotals.reserve(static_cast<size_t>(repeats));
    ControlNumbers reference;

    for (int run = 0; run < repeats; ++run) {
        FLIPSimulator sim(cfg);
        sim.initialize();
        // Diagnostics do not affect the benchmark control values.
        sim.collectDiagnostics = false;

        // Only the stepping loop is timed: no initialization, no drawing, no I/O.
        const auto start = Benchmark::now();
        if (measurePhases) {
            StepTiming phases;
            for (int s = 0; s < cfg.numSteps; ++s) {
                sim.currentStep = s;
                sim.stepTimed(cfg.dt, phases);
            }
            result.phaseTotals.push_back(phases);
        } else {
            for (int s = 0; s < cfg.numSteps; ++s) {
                sim.currentStep = s;
                sim.step(cfg.dt);
            }
        }
        const auto end = Benchmark::now();
        runTimes.push_back(Benchmark::elapsedMs(start, end));

        const ControlNumbers control = computeControlNumbers(sim);
        if (run == 0) {
            reference = control;
            result.particles = static_cast<int>(sim.particles.size());
        } else if (!closeEnough(control.meanX, reference.meanX) ||
                   !closeEnough(control.meanY, reference.meanY) ||
                   !closeEnough(control.kineticEnergy, reference.kineticEnergy)) {
            result.controlStable = false;
        }
    }

    result.total_ms    = median(runTimes);
    result.min_ms      = *std::min_element(runTimes.begin(), runTimes.end());
    result.max_ms      = *std::max_element(runTimes.begin(), runTimes.end());
    result.ms_per_step = result.total_ms / static_cast<double>(cfg.numSteps);
    result.meanX         = reference.meanX;
    result.meanY         = reference.meanY;
    result.kineticEnergy = reference.kineticEnergy;
    return result;
}

void printReferenceResult(const ReferenceResult& r) {
    std::cout << "\n========== REFERENCE BENCHMARK ==========" << std::endl;
    std::cout << "Version:            " << r.version << std::endl;
    std::cout << "Threads:            " << r.threads << std::endl;
    std::cout << "Grid:               " << r.gridNX << " x " << r.gridNY << std::endl;
    std::cout << "Particles:          " << r.particles << std::endl;
    std::cout << "Steps:              " << r.steps << std::endl;
    std::cout << "Seed:               " << r.seed << std::endl;
    std::cout << "Repeats:            " << r.repeats << std::endl;
    std::cout << std::fixed << std::setprecision(3);
    std::cout << "---------------------------------------" << std::endl;
    std::cout << "Total (median):     " << r.total_ms << " ms"
              << "   (min " << r.min_ms << ", max " << r.max_ms << ")" << std::endl;
    std::cout << "Per step:           " << r.ms_per_step << " ms" << std::endl;
    std::cout << std::setprecision(6);
    std::cout << "---------------------------------------" << std::endl;
    std::cout << "Control: mean x:    " << r.meanX << std::endl;
    std::cout << "Control: mean y:    " << r.meanY << std::endl;
    std::cout << "Control: kinetic E: " << r.kineticEnergy << std::endl;
    std::cout << "Control stable across repeats: "
              << (r.controlStable ? "YES" : "NO (WARNING)") << std::endl;
    std::cout << "=========================================" << std::endl;
}

bool writeReferenceDetails(const ReferenceResult& reference, const ReferenceResult& phases,
                           const std::string& filename) {
    if (!reference.controlStable || !phases.controlStable ||
        reference.threads != phases.threads || reference.particles != phases.particles ||
        !closeEnough(phases.meanX, reference.meanX) || !closeEnough(phases.meanY, reference.meanY) ||
        !closeEnough(phases.kineticEnergy, reference.kineticEnergy)) {
        std::cerr << "[Benchmark] Phase timing did not reproduce the reference controls.\n";
        return false;
    }

    const auto directory = std::filesystem::path(filename).parent_path();
    if (!directory.empty()) {
        std::filesystem::create_directories(directory);
    }
    std::ofstream file(filename);
    file << "ponavljanje,ukupno_ms,ms_po_koraku,p2g_ms_po_koraku,gravity_ms_po_koraku,"
            "pressure_ms_po_koraku,g2p_ms_po_koraku,advection_ms_po_koraku\n"
         << std::fixed << std::setprecision(9);
    const double steps = reference.steps;
    for (size_t i = 0; i < reference.repeatTimes_ms.size(); ++i) {
        const auto& timing = phases.phaseTotals.at(i);
        const double total = reference.repeatTimes_ms[i];
        file << i + 1 << ',' << total << ',' << total / steps << ','
             << timing.particleToGrid_ms / steps << ',' << timing.applyGravity_ms / steps << ','
             << timing.pressureSolve_ms / steps << ',' << timing.gridToParticle_ms / steps << ','
             << timing.advection_ms / steps << '\n';
    }
    file.close();
    if (!file) {
        std::cerr << "[Benchmark] Could not write repeat and phase timings to " << filename << '\n';
    }
    return static_cast<bool>(file);
}

void appendReferenceCSV(const ReferenceResult& r, const std::string& filename) {
    namespace fs = std::filesystem;
    const fs::path parent = fs::path(filename).parent_path();
    if (!parent.empty()) {
        fs::create_directories(parent);
    }

    bool writeHeader = true;
    {
        std::ifstream check(filename);
        if (check.good()) {
            writeHeader = false;
        }
    }

    std::ofstream file(filename, std::ios::app);
    if (!file.is_open()) {
        std::cerr << "[Benchmark] Could not open " << filename << " for writing." << std::endl;
        return;
    }

    if (writeHeader) {
        file << "verzija,broj_niti,ukupno_ms,ms_po_koraku,broj_cestica,koraka,mreza,"
             << "ponavljanja,prosj_x,prosj_y,kineticka_energija\n";
    }

    file << r.version << ","
         << r.threads << ","
         << std::fixed << std::setprecision(3)
         << r.total_ms << ","
         << r.ms_per_step << ","
         << r.particles << ","
         << r.steps << ","
         << r.gridNX << "x" << r.gridNY << ","
         << r.repeats << ","
         << std::setprecision(9)
         << r.meanX << ","
         << r.meanY << ","
         << r.kineticEnergy << "\n";

        std::cout << "[Benchmark] Reference row appended to " << filename << std::endl;
}
