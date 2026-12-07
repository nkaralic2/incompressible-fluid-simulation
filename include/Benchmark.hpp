#ifndef BENCHMARK_HPP
#define BENCHMARK_HPP

/**
 * @file Benchmark.hpp
 * @brief Performance measurement utilities for the FLIP simulator.
 *
 * Uses std::chrono::steady_clock for timing individual simulation stages
 * and records results in CSV format.
 *
 * Two kinds of benchmark live here:
 *   1. Per-phase benchmark (class Benchmark): times every stage of a step.
 *   2. Reference benchmark (runReferenceBenchmark): one FIXED, reproducible
 *      configuration whose single CSV row is comparable across code versions.
 */

#include "FLIPSimulator.hpp"

#include <chrono>
#include <string>
#include <vector>

/**
 * @struct StepTiming
 * @brief Timing data for a single simulation step, broken down by stage.
 */
struct StepTiming {
    double particleToGrid_ms = 0.0;
    double applyGravity_ms   = 0.0;
    double pressureSolve_ms  = 0.0;
    double gridToParticle_ms = 0.0;
    double advection_ms      = 0.0;
    double total_ms          = 0.0;
};

/**
 * @class Benchmark
 * @brief Collects and exports per-step timing and aggregate statistics.
 */
class Benchmark {
public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;

    std::vector<StepTiming> stepTimings;

    // Aggregate totals (ms)
    double totalSimTime_ms       = 0.0;
    double totalP2G_ms           = 0.0;
    double totalGravity_ms       = 0.0;
    double totalPressure_ms      = 0.0;
    double totalG2P_ms           = 0.0;
    double totalAdvection_ms     = 0.0;

    // Configuration metadata
    int gridNX = 0, gridNY = 0;
    int numParticles = 0;
    int numSteps = 0;
    int pressureIterations = 0;
    float flipAlpha = 0.0f;

    /// Reserve space for step timings.
    void reserve(int steps);

    /// Record timing for one step.
    void addStepTiming(const StepTiming& t);

    /// Compute aggregate totals from step timings.
    void computeTotals();

    /// Print a summary to stdout.
    void printSummary() const;

    /// Export detailed per-step timings to CSV.
    void exportCSV(const std::string& filename) const;

    /// Export a summary row (for comparing configurations) to CSV.
    void exportSummaryCSV(const std::string& filename) const;

    /// Helper: get current time point.
    static TimePoint now() { return Clock::now(); }

    /// Helper: compute elapsed milliseconds between two time points.
    static double elapsedMs(TimePoint start, TimePoint end) {
        return std::chrono::duration<double, std::milli>(end - start).count();
    }
};

// ============================================================================
// Reference benchmark (fixed seed, fixed particle count, fixed step count)
// ============================================================================

/**
 * @struct ReferenceResult
 * @brief Outcome of the reference benchmark: timing plus control numbers.
 *
 * The control numbers (mean particle position and total kinetic energy after
 * the last step) tell us whether an optimized version still computes the same
 * physics as v0-naive.
 */
struct ReferenceResult {
    std::string version;          ///< Label of the code version, e.g. "v0-naive"
    int threads      = 1;         ///< Number of threads (1 for sequential code)
    int gridNX       = 0;
    int gridNY       = 0;
    int particles    = 0;
    int steps        = 0;
    int repeats      = 0;
    unsigned int seed = 0;

    double total_ms    = 0.0;     ///< Median total time of the stepping loop
    double min_ms      = 0.0;     ///< Fastest repeat
    double max_ms      = 0.0;     ///< Slowest repeat
    double ms_per_step = 0.0;     ///< total_ms / steps

    double meanX         = 0.0;   ///< Control number: mean particle x
    double meanY         = 0.0;   ///< Control number: mean particle y
    double kineticEnergy = 0.0;   ///< Control number: total kinetic energy

    bool controlStable = true;    ///< Control numbers identical across repeats
    std::vector<double> repeatTimes_ms;
    std::vector<StepTiming> phaseTotals;
};

/// The frozen configuration used by the reference benchmark.
SimConfig referenceConfig();

/// Actual size of a representative OpenMP team (1 without OpenMP).
int benchmarkThreadCount();

/// Run the reference benchmark `repeats` times and report the median.
ReferenceResult runReferenceBenchmark(const std::string& version, int repeats,
                                      const SimConfig& cfg = referenceConfig(), bool measurePhases = false);

/// Print a human-readable summary of a reference result.
void printReferenceResult(const ReferenceResult& result);

/// Append one CSV row (header written only if the file does not exist yet).
void appendReferenceCSV(const ReferenceResult& result, const std::string& filename);

/// Export ordinary run times and phase timings from separate runs. Check matching controls.
bool writeReferenceDetails(const ReferenceResult& reference, const ReferenceResult& phases,
                           const std::string& filename);

#endif // BENCHMARK_HPP
