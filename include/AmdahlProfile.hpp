#pragma once

#ifdef FLUID_AMDAHL_PROFILE
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>

namespace amdahl {

enum class Region {
    step, p2gClear, p2gScatter, p2gNormalize, cellSetup, cellReset, cellMark,
    extrapInit, extrapFrontier, extrapAverage, extrapPublish, savePrevious,
    gravityEdge, gravityInterior, walls, divergenceEdge, divergenceInterior,
    pressureSetup, pressureActive, jacobiControl, jacobiUpdate, jacobiResidual, pressureCopy,
    gradientEdge, gradientInterior, g2pSetup, g2pLoop, advectSetup, advectLoop,
    fusedSetup, fusedLoop, count
};

inline constexpr std::array regionNames = {
    "step.other", "p2g.clear", "p2g.scatter", "p2g.normalize", "cells.setup",
    "cells.reset", "cells.mark", "extrapolation.init", "extrapolation.frontier",
    "extrapolation.average", "extrapolation.publish", "velocity.save_previous",
    "gravity.edge", "gravity.interior", "boundary.velocity", "pressure.divergence_edge",
    "pressure.divergence_interior", "pressure.setup", "pressure.active", "pressure.jacobi_control",
    "pressure.jacobi_update", "pressure.jacobi_residual", "pressure.copy",
    "pressure.gradient_edge", "pressure.gradient_interior", "g2p.setup", "g2p.loop",
    "advection.setup", "advection.loop", "fused.setup", "fused.loop"
};
static_assert(regionNames.size() == static_cast<std::size_t>(Region::count));

struct Sample {
    std::int64_t ns = 0;
    std::int64_t calls = 0;
};

class Scope;
struct Profile {
    std::array<std::array<Sample, 2>, regionNames.size()> regions{};
    Scope* scope = nullptr;
    int pressureSteps = 0;
    int eligiblePressureSteps = 0;
    int minActive = std::numeric_limits<int>::max();
    int maxActive = 0;
    std::int64_t jacobiIterations = 0;
    std::int64_t jacobiChecks = 0;
    std::int64_t eligibleIterations = 0;
    std::int64_t eligibleChecks = 0;
    std::int64_t initializationNs = 0;

    bool write(const std::string& filename) const {
        const auto parent = std::filesystem::path(filename).parent_path();
        if (!parent.empty()) std::filesystem::create_directories(parent);
        std::ofstream stream(filename);
        stream << "region,omp_eligible,elapsed_ns,calls,pressure_steps,eligible_pressure_steps,"
                  "min_active_cells,max_active_cells,jacobi_iterations,jacobi_checks,"
                  "eligible_jacobi_iterations,eligible_jacobi_checks,initialization_ns\n";
        for (std::size_t region = 0; region < regions.size(); ++region) {
            for (int eligible = 0; eligible <= 1; ++eligible) {
                const auto& sample = regions[region][eligible];
                if (!sample.calls) continue;
                stream << regionNames[region] << ',' << eligible << ',' << sample.ns << ','
                       << sample.calls << ',' << pressureSteps << ',' << eligiblePressureSteps
                       << ',' << minActive << ',' << maxActive << ',' << jacobiIterations
                       << ',' << jacobiChecks << ',' << eligibleIterations << ',' << eligibleChecks
                       << ',' << initializationNs << '\n';
            }
        }
        stream.close();
        return pressureSteps > 0 && static_cast<bool>(stream);
    }
};

inline thread_local Profile* active = nullptr;

class Session {
public:
    explicit Session(Profile* profile) : previous_(active) { active = profile; }
    ~Session() { active = previous_; }
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;
private:
    Profile* previous_;
};

// Exclusive intervals: each timestamp stops one category and starts the next.
// The profile build is sequential, so the timed body is the scalar fallback.
class Scope {
public:
    explicit Scope(Region region, bool eligible = false) : profile_(active) {
        if (!profile_) return;
        const auto now = Clock::now();
        parent_ = profile_->scope;
        if (parent_) parent_->stop(now);
        profile_->scope = this;
        start(region, eligible, now);
    }

    ~Scope() {
        if (!profile_) return;
        const auto now = Clock::now();
        stop(now);
        profile_->scope = parent_;
        if (parent_) parent_->start_ = now;
    }

    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;

    void next(Region region, bool eligible = false) {
        if (!profile_) return;
        const auto now = Clock::now();
        stop(now);
        start(region, eligible, now);
    }

private:
    using Clock = std::chrono::steady_clock;

    void start(Region region, bool eligible, Clock::time_point now) {
        sample_ = &profile_->regions[static_cast<std::size_t>(region)][eligible];
        ++sample_->calls;
        start_ = now;
    }

    void stop(Clock::time_point now) {
        sample_->ns += std::chrono::duration_cast<std::chrono::nanoseconds>(now - start_).count();
    }

    Profile* profile_;
    Scope* parent_ = nullptr;
    Sample* sample_ = nullptr;
    Clock::time_point start_;
};

inline void pressure(int cells, int iterations, int checkEvery, bool eligible) {
    if (!active) return;
    ++active->pressureSteps;
    active->minActive = std::min(active->minActive, cells);
    active->maxActive = std::max(active->maxActive, cells);
    const int checks = iterations / checkEvery + (iterations % checkEvery != 0);
    active->jacobiIterations += iterations;
    active->jacobiChecks += checks;
    if (eligible) {
        ++active->eligiblePressureSteps;
        active->eligibleIterations += iterations;
        active->eligibleChecks += checks;
    }
}

} // namespace amdahl

#define AMDAHL_SCOPE(variable, region) amdahl::Scope variable(amdahl::Region::region)
#define AMDAHL_NEXT(variable, region) variable.next(amdahl::Region::region)
#define AMDAHL_NEXT_ELIGIBLE(variable, region, eligible) variable.next(amdahl::Region::region, eligible)
#define AMDAHL_PRESSURE(cells, iterations, every, eligible) amdahl::pressure(cells, iterations, every, eligible)
#else
#define AMDAHL_SCOPE(variable, region) ((void)0)
#define AMDAHL_NEXT(variable, region) ((void)0)
#define AMDAHL_NEXT_ELIGIBLE(variable, region, eligible) ((void)0)
#define AMDAHL_PRESSURE(cells, iterations, every, eligible) ((void)0)
#endif
