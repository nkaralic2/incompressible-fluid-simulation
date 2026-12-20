/**
 * @file FLIPSimulator.cpp
 * @brief Implementation of the PIC/FLIP fluid simulator.
 *
 * The same implementation serves serial and OpenMP builds. With USE_OPENMP
 * disabled, the OpenMP directives are ignored and the stages run serially.
 */

#include "FLIPSimulator.hpp"
#include "AmdahlProfile.hpp"
#include "Benchmark.hpp"

#include <cmath>
#include <algorithm>
#include <cstdint>
#include <iostream>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <cassert>
#include <random>
#include <stdexcept>
#include <filesystem>

#if defined(__AVX2__) && !defined(FLUID_DISABLE_SIMD)
#include <immintrin.h>
#define FLUID_HAS_AVX2_G2P 1
#else
#define FLUID_HAS_AVX2_G2P 0
#endif

#ifdef _OPENMP
#include <omp.h>
#endif

namespace {

namespace fs = std::filesystem;

// Grid sweeps need more work to amortize team startup than particle loops.
constexpr std::size_t kMinParallelGridCells = 262144;
constexpr int kMinParallelParticles = 4096;

#if FLUID_HAS_AVX2_G2P
inline void avx2NormalizeFields(float* field, const float* weights, int count) {
    int i = 0;
    const __m256 zero = _mm256_setzero_ps();
    for (; i + 8 <= count; i += 8) {
        __m256 value = _mm256_loadu_ps(field + i);
        __m256 weight = _mm256_loadu_ps(weights + i);
        __m256 divided = _mm256_div_ps(value, weight);
        __m256 keep = _mm256_cmp_ps(weight, zero, _CMP_GT_OQ);
        __m256 result = _mm256_blendv_ps(zero, divided, keep);
        _mm256_storeu_ps(field + i, result);
    }
    for (; i < count; ++i) {
        field[i] = weights[i] > 0.0f ? field[i] / weights[i] : 0.0f;
    }
}
#endif

[[maybe_unused]] bool gridParallelWork(int nx, int ny) {
    return static_cast<std::size_t>(nx) * static_cast<std::size_t>(ny) >= kMinParallelGridCells;
}

bool shouldParallelizeGrid(int nx, int ny) {
#ifdef _OPENMP
    return gridParallelWork(nx, ny) && omp_get_max_threads() > 1;
#else
    (void)nx;
    (void)ny;
    return false;
#endif
}

[[maybe_unused]] bool particleParallelWork(int count) {
    return count >= kMinParallelParticles;
}

bool shouldParallelizeParticles(int count) {
#ifdef _OPENMP
    return particleParallelWork(count) && omp_get_max_threads() > 1;
#else
    (void)count;
    return false;
#endif
}

SimConfig checkedConfig(const SimConfig& config) {
    std::string error;
    if (!config.validate(error)) {
        throw std::invalid_argument("Invalid simulation configuration: " + error);
    }
    return config;
}

void prepareParticleOutput(const std::string& directory) {
    fs::create_directories(directory);
    for (const fs::directory_entry& entry : fs::directory_iterator(directory)) {
        const std::string filename = entry.path().filename().string();
        if (entry.is_regular_file() &&
            filename.rfind("particles_", 0) == 0 &&
            entry.path().extension() == ".csv") {
            fs::remove(entry.path());
        }
    }
}

}

namespace {

/// Brzi floor: jedna cjelobrojna konverzija + korekcija za negativne brojeve.
inline int fastFloor(float x) {
    const int i = static_cast<int>(x);
    return i - (x < static_cast<float>(i) ? 1 : 0);
}

inline int clampInt(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

/// 4 indeksa lica + 4 bilinearne tezine. Racuna se jednom po cestici i koristi
/// za u i uPrev (odnosno v i vPrev).
struct Stencil {
    int   i00, i10, i01, i11;
    float w00, w10, w01, w11;
};

/// u-lica: (i*dx, (j+0.5)*dx), i in [0,NX], j in [0,NY-1].
/// Cestice su uvijek unutar [dx+r, W-dx-r], pa su indeksi vec u opsegu;
/// clamp je samo jednom po osi, kao zastita od NaN / izlaska iz domene.
inline Stencil makeUStencil(const Grid& g, float px, float py) {
    const float gx = px * g.invDx;
    const float gy = py * g.invDx - 0.5f;
    int i0 = fastFloor(gx);
    int j0 = fastFloor(gy);
    const float sx = gx - static_cast<float>(i0);
    const float sy = gy - static_cast<float>(j0);
    i0 = clampInt(i0, 0, g.NX - 1);
    j0 = clampInt(j0, 0, g.NY - 2);
    Stencil s;
    s.i00 = g.uIndex(i0,     j0);
    s.i10 = g.uIndex(i0 + 1, j0);
    s.i01 = g.uIndex(i0,     j0 + 1);
    s.i11 = g.uIndex(i0 + 1, j0 + 1);
    s.w00 = (1.0f - sx) * (1.0f - sy);
    s.w10 = sx * (1.0f - sy);
    s.w01 = (1.0f - sx) * sy;
    s.w11 = sx * sy;
    return s;
}

/// v-lica: ((i+0.5)*dx, j*dx), i in [0,NX-1], j in [0,NY].
inline Stencil makeVStencil(const Grid& g, float px, float py) {
    const float gx = px * g.invDx - 0.5f;
    const float gy = py * g.invDx;
    int i0 = fastFloor(gx);
    int j0 = fastFloor(gy);
    const float sx = gx - static_cast<float>(i0);
    const float sy = gy - static_cast<float>(j0);
    i0 = clampInt(i0, 0, g.NX - 2);
    j0 = clampInt(j0, 0, g.NY - 1);
    Stencil s;
    s.i00 = g.vIndex(i0,     j0);
    s.i10 = g.vIndex(i0 + 1, j0);
    s.i01 = g.vIndex(i0,     j0 + 1);
    s.i11 = g.vIndex(i0 + 1, j0 + 1);
    s.w00 = (1.0f - sx) * (1.0f - sy);
    s.w10 = sx * (1.0f - sy);
    s.w01 = (1.0f - sx) * sy;
    s.w11 = sx * sy;
    return s;
}

inline float sampleField(const float* f, const Stencil& s) {
    return s.w00 * f[s.i00] + s.w10 * f[s.i10] + s.w01 * f[s.i01] + s.w11 * f[s.i11];
}

} // namespace

bool SimConfig::validate(std::string& error) const {
    if (gridNX < 4 || gridNY < 4) {
        error = "gridNX and gridNY must both be at least 4";
    } else if (!(domainWidth > 0.0f) || !std::isfinite(domainWidth)) {
        error = "domainWidth must be finite and positive";
    } else if (particlesPerCell < 1) {
        error = "particlesPerCell must be positive";
    } else if (!(particleRadius >= 0.0f && particleRadius < cellSize())) {
        error = "particleRadius must be non-negative and smaller than cell size";
    } else if (!(dt > 0.0f) || !std::isfinite(dt)) {
        error = "dt must be finite and positive";
    } else if (!(density > 0.0f) || !std::isfinite(density)) {
        error = "density must be finite and positive";
    } else if (pressureIterations < 1) {
        error = "pressureIterations must be positive";
    } else if (!(pressureTolerance > 0.0f) || !std::isfinite(pressureTolerance)) {
        error = "pressureTolerance must be finite and positive";
    } else if (!(flipAlpha >= 0.0f && flipAlpha <= 1.0f)) {
        error = "flipAlpha must be between 0 and 1";
    } else if (numSteps < 0 || outputInterval < 0) {
        error = "numSteps and outputInterval must be non-negative";
    } else if (!(damLeft >= 0.0f && damLeft < damRight && damRight <= 1.0f &&
                 damBottom >= 0.0f && damBottom < damTop && damTop <= 1.0f)) {
        error = "dam bounds must be ordered fractions inside [0, 1]";
    } else {
        return true;
    }
    return false;
}

// ============================================================================
// Construction & Initialization
// ============================================================================

FLIPSimulator::FLIPSimulator(const SimConfig& cfg)
    : config(checkedConfig(cfg))
    , grid(config.gridNX, config.gridNY, config.cellSize())
    , pressureSolver(config.pressureIterations, config.density, config.pressureTolerance)
{
    const auto faceCount = std::max(grid.u.size(), grid.v.size());
    extrapolationValid.reserve(faceCount);
    extrapolationQueued.reserve(faceCount);
    extrapolationFront.reserve(faceCount);
    extrapolationCandidates.reserve(faceCount);
    extrapolationValues.reserve(faceCount);
}

void FLIPSimulator::initialize() {
    initializeGrid();
    initializeParticles();
    std::cout << "[Init] Grid: " << config.gridNX << "x" << config.gridNY
              << ", dx=" << config.cellSize()
              << ", domain=" << config.domainWidth << "x" << config.domainHeight()
              << std::endl;
    std::cout << "[Init] Particles: " << particles.size()
              << ", FLIP alpha=" << config.flipAlpha
              << ", dt=" << config.dt
              << std::endl;
}

void FLIPSimulator::initializeGrid() {
    // Mark boundary cells as SOLID (one-cell-thick border)
    for (int j = 0; j < grid.NY; ++j) {
        for (int i = 0; i < grid.NX; ++i) {
            if (i == 0 || i == grid.NX - 1 || j == 0 || j == grid.NY - 1) {
                grid.cellType[grid.cellIndex(i, j)] = CellType::SOLID;
            } else {
                grid.cellType[grid.cellIndex(i, j)] = CellType::AIR;
            }
        }
    }
}

void FLIPSimulator::initializeParticles() {
    particles.clear();

    float dx = config.cellSize();
    float domH = config.domainHeight();

    // Dam-break region in world coordinates (offset by 1 cell to avoid solids)
    float xMin = config.damLeft * config.domainWidth + dx;   // stay inside solid border
    float xMax = config.damRight * config.domainWidth;
    float yMin = config.damBottom * domH + dx;
    float yMax = config.damTop * domH;

    // Clamp to be inside the solid boundary
    float solidMargin = dx + config.particleRadius;
    xMin = std::max(xMin, solidMargin);
    xMax = std::min(xMax, config.domainWidth - solidMargin);
    yMin = std::max(yMin, solidMargin);
    yMax = std::min(yMax, domH - solidMargin);

    // Place particles in a sub-grid pattern within each cell
    // particlesPerCell = 4 means 2x2 sub-grid
    int subN = static_cast<int>(std::sqrt(static_cast<float>(config.particlesPerCell)));
    if (subN < 1) subN = 1;
    float subDx = dx / static_cast<float>(subN);

    std::mt19937 rng(config.seed);
    std::uniform_real_distribution<float> jitter(-0.25f * subDx, 0.25f * subDx);

    for (float y = yMin; y < yMax; y += subDx) {
        for (float x = xMin; x < xMax; x += subDx) {
            float px = x + 0.5f * subDx + jitter(rng);
            float py = y + 0.5f * subDx + jitter(rng);

            // Ensure particle is inside domain (not in solid cells)
            px = std::max(solidMargin, std::min(px, config.domainWidth - solidMargin));
            py = std::max(solidMargin, std::min(py, domH - solidMargin));

            // Verify the cell is not SOLID
            int ci = static_cast<int>(px / dx);
            int cj = static_cast<int>(py / dx);
            ci = std::max(0, std::min(ci, grid.NX - 1));
            cj = std::max(0, std::min(cj, grid.NY - 1));
            if (grid.cellType[grid.cellIndex(ci, cj)] == CellType::SOLID) {
                continue;
            }

            Particle p;
            p.x = px;
            p.y = py;
            p.vx = 0.0f;
            p.vy = 0.0f;
            particles.push_back(p);
        }
    }

    std::cout << "[Init] Created " << particles.size() << " particles in dam-break region."
              << std::endl;
}

// ============================================================================
// Main simulation loop
// ============================================================================

template <typename Measure>
void FLIPSimulator::stepImpl(float dt, Measure measure) {
    measure(&StepTiming::particleToGrid_ms, [&] {
        particleToGrid();
        updateCellTypes();
        extrapolateVelocities();
        savePreviousVelocities();
    });
    measure(&StepTiming::applyGravity_ms, [&] {
        applyGravity(dt);
        applyBoundaryConditions();
    });
    measure(&StepTiming::pressureSolve_ms, [&] {
        solvePressure(dt);
        applyBoundaryConditions();
        if (collectDiagnostics) {
            pressureSolver.computeDivergence(grid);
            divAfterProjection = pressureSolver.computeMaxDivergence(grid);
        }
    });
    // G2P + advekcija fuzirani u jedan prolaz (advection_ms ostaje 0).
    measure(&StepTiming::gridToParticle_ms, [&] { gridToParticleAndAdvect(dt); });
}

void FLIPSimulator::step(float dt) {
    AMDAHL_SCOPE(profile, step);
    stepImpl(dt, [](double StepTiming::*, auto phase) { phase(); });
}

void FLIPSimulator::stepTimed(float dt, StepTiming& timing) {
    const auto start = Benchmark::now();
    auto previous = start;
    stepImpl(dt, [&](double StepTiming::*elapsed, auto phase) {
        phase();
        const auto end = Benchmark::now();
        timing.*elapsed += Benchmark::elapsedMs(previous, end);
        previous = end;
    });
    timing.total_ms += Benchmark::elapsedMs(start, previous);
}

void FLIPSimulator::run() {
    if (config.enableOutput && config.outputInterval > 0) {
        prepareParticleOutput(config.outputDir);
    }

    for (int s = 0; s < config.numSteps; ++s) {
        currentStep = s;
        collectDiagnostics = ((s + 1) % 50 == 0 || s == 0 || s == config.numSteps - 1);
        step(config.dt);

        // Output particle data at configured intervals
        if (config.enableOutput && config.outputInterval > 0 &&
            (s % config.outputInterval == 0 || s == config.numSteps - 1)) {
            writeParticleData(s);
        }

        // Progress report
        if ((s + 1) % 50 == 0 || s == 0 || s == config.numSteps - 1) {
            std::cout << "[Step " << std::setw(4) << (s + 1) << "/" << config.numSteps
                      << "] particles=" << particles.size()
                      << "  divBefore=" << std::scientific << std::setprecision(4) << divBeforeProjection
                      << "  divAfter=" << divAfterProjection
                      << std::fixed << std::setprecision(4)
                      << std::endl;
        }
    }
}

// ============================================================================
// STAGE 2: Particle to Grid (P2G)
// ============================================================================

void FLIPSimulator::particleToGrid() {
    AMDAHL_SCOPE(profile, p2gClear);
    std::fill(grid.u.begin(), grid.u.end(), 0.0f);
    std::fill(grid.uWeight.begin(), grid.uWeight.end(), 0.0f);
    std::fill(grid.v.begin(), grid.v.end(), 0.0f);
    std::fill(grid.vWeight.begin(), grid.vWeight.end(), 0.0f);

    AMDAHL_NEXT(profile, p2gScatter);
    float* const u  = grid.u.data();
    float* const uW = grid.uWeight.data();
    float* const v  = grid.v.data();
    float* const vW = grid.vWeight.data();

    for (const auto& p : particles) {
        // Neiskoristene w00..w11 i provjere granica iz v0 su uklonjene:
        // stencil vraca vec izracunate tezine i indekse u validnom opsegu.
        const Stencil su = makeUStencil(grid, p.x, p.y);
        u[su.i00] += su.w00 * p.vx;  uW[su.i00] += su.w00;
        u[su.i10] += su.w10 * p.vx;  uW[su.i10] += su.w10;
        u[su.i01] += su.w01 * p.vx;  uW[su.i01] += su.w01;
        u[su.i11] += su.w11 * p.vx;  uW[su.i11] += su.w11;

        const Stencil sv = makeVStencil(grid, p.x, p.y);
        v[sv.i00] += sv.w00 * p.vy;  vW[sv.i00] += sv.w00;
        v[sv.i10] += sv.w10 * p.vy;  vW[sv.i10] += sv.w10;
        v[sv.i01] += sv.w01 * p.vy;  vW[sv.i01] += sv.w01;
        v[sv.i11] += sv.w11 * p.vy;  vW[sv.i11] += sv.w11;
    }

    AMDAHL_NEXT(profile, p2gNormalize);
#if FLUID_HAS_AVX2_G2P
    avx2NormalizeFields(u, uW, grid.uSize());
    avx2NormalizeFields(v, vW, grid.vSize());
#else
#ifndef FLUID_DISABLE_SIMD
    #pragma omp simd
#endif
    for (int idx = 0; idx < grid.uSize(); ++idx) {
        if (uW[idx] > 0.0f) u[idx] /= uW[idx]; else u[idx] = 0.0f;
    }
#ifndef FLUID_DISABLE_SIMD
    #pragma omp simd
#endif
    for (int idx = 0; idx < grid.vSize(); ++idx) {
        if (vW[idx] > 0.0f) v[idx] /= vW[idx]; else v[idx] = 0.0f;
    }
#endif
}

// ============================================================================
// Cell type classification
// ============================================================================

void FLIPSimulator::updateCellTypes() {
    AMDAHL_SCOPE(profile, cellSetup);
    const float invDx = grid.invDx;
    int NX = grid.NX;
    int NY = grid.NY;

    auto resetRow = [&](int j) {
#ifndef FLUID_DISABLE_SIMD
        #pragma omp simd
#endif
        for (int i = 0; i < NX; ++i) {
            int idx = grid.cellIndex(i, j);
            if (grid.cellType[idx] != CellType::SOLID) {
                grid.cellType[idx] = CellType::AIR;
            }
        }
    };

    // Reset non-solid cells to AIR.
    AMDAHL_NEXT_ELIGIBLE(profile, cellReset, gridParallelWork(NX, NY));
    if (shouldParallelizeGrid(NX, NY)) {
        #pragma omp parallel for schedule(static)
        for (int j = 0; j < NY; ++j) {
            resetRow(j);
        }
    } else {
        for (int j = 0; j < NY; ++j) {
            resetRow(j);
        }
    }

    AMDAHL_NEXT(profile, cellMark);
    // Mark cells containing particles as FLUID
    for (const auto& p : particles) {
        int ci = static_cast<int>(p.x * invDx);
        int cj = static_cast<int>(p.y * invDx);
        ci = std::max(0, std::min(ci, NX - 1));
        cj = std::max(0, std::min(cj, NY - 1));
        int idx = grid.cellIndex(ci, cj);
        if (grid.cellType[idx] != CellType::SOLID) {
            grid.cellType[idx] = CellType::FLUID;
        }
    }
}

// ============================================================================
// Velocity extrapolation (fluid -> air)
// ============================================================================

// Ekstrapolacija jednog polja lica dimenzija W x H (indeks = j*W + i).
// Umjesto 3 prolaza kroz CIJELU mrezu radi se samo na "granici": lica koja su
// u prethodnom sloju postala validna. Lice dobiva prosjek validnih
// susjeda (lijevo, desno, dolje, gore) s pocetka sloja.
void FLIPSimulator::extrapolateFaces(std::vector<float>& f, const std::vector<float>& weight,
                                    int W, int H, int layers) {
    AMDAHL_SCOPE(profile, extrapInit);
    const std::size_t n = f.size();
    auto& valid = extrapolationValid;
    auto& queued = extrapolationQueued;
    auto& front = extrapolationFront;
    auto& cand = extrapolationCandidates;
    auto& vals = extrapolationValues;
    valid.resize(n);
    queued.assign(n, 0);
    front.clear();

    for (std::size_t k = 0; k < n; ++k) {
        valid[k] = weight[k] > 0.0f;
        if (valid[k]) front.push_back(static_cast<int>(k));
    }

    for (int layer = 0; layer < layers; ++layer) {
        // 1) kandidati = nevalidni susjedi lica sa granice
        AMDAHL_NEXT(profile, extrapFrontier);
        cand.clear();
        for (const int k : front) {
            const int j = k / W;
            const int i = k - j * W;
            if (i > 0     && !valid[k - 1] && !queued[k - 1]) { queued[k - 1] = 1; cand.push_back(k - 1); }
            if (i < W - 1 && !valid[k + 1] && !queued[k + 1]) { queued[k + 1] = 1; cand.push_back(k + 1); }
            if (j > 0     && !valid[k - W] && !queued[k - W]) { queued[k - W] = 1; cand.push_back(k - W); }
            if (j < H - 1 && !valid[k + W] && !queued[k + W]) { queued[k + W] = 1; cand.push_back(k + W); }
        }
        if (cand.empty()) break;

        // 2) prosjek validnih susjeda (nista se jos ne upisuje u valid)
        AMDAHL_NEXT(profile, extrapAverage);
        vals.resize(cand.size());
#ifndef FLUID_DISABLE_SIMD
        #pragma omp simd
#endif
        for (std::size_t c = 0; c < cand.size(); ++c) {
            const int k = cand[c];
            const int j = k / W;
            const int i = k - j * W;
            float sum = 0.0f;
            int count = 0;
            if (i > 0     && valid[k - 1]) { sum += f[k - 1]; ++count; }
            if (i < W - 1 && valid[k + 1]) { sum += f[k + 1]; ++count; }
            if (j > 0     && valid[k - W]) { sum += f[k - W]; ++count; }
            if (j < H - 1 && valid[k + W]) { sum += f[k + W]; ++count; }
            vals[c] = sum / static_cast<float>(count);   // count >= 1 po konstrukciji
        }

        AMDAHL_NEXT(profile, extrapPublish);
        // 3) upis; nova lica postaju granica sljedeceg sloja
#ifndef FLUID_DISABLE_SIMD
        #pragma omp simd
#endif
        for (std::size_t c = 0; c < cand.size(); ++c) {
            const int k = cand[c];
            f[k] = vals[c];
            valid[k] = 1;
            queued[k] = 0;
        }
        front.swap(cand);
    }
}

void FLIPSimulator::extrapolateVelocities() {
    // u-lica: (NX+1) x NY, v-lica: NX x (NY+1); raspored j*W + i (kao uIndex/vIndex)
    extrapolateFaces(grid.u, grid.uWeight, grid.NX + 1, grid.NY, 3);
    extrapolateFaces(grid.v, grid.vWeight, grid.NX,     grid.NY + 1, 3);
}

// ============================================================================
// Save previous velocities (for FLIP)
// ============================================================================

void FLIPSimulator::savePreviousVelocities() {
    AMDAHL_SCOPE(profile, savePrevious);
    // Copy current grid velocities to "previous" buffers.
    // These are the post-P2G velocities BEFORE forces and pressure correction.
    // The FLIP update computes: delta = corrected - previous
    std::copy(grid.u.begin(), grid.u.end(), grid.uPrev.begin());
    std::copy(grid.v.begin(), grid.v.end(), grid.vPrev.begin());
}

// ============================================================================
// STAGE 3: External forces (gravity)
// ============================================================================

void FLIPSimulator::applyGravity(float dt) {
    AMDAHL_SCOPE(profile, gravityEdge);
    const int NX = grid.NX;
    const int NY = grid.NY;
    const float gravityStep = config.gravity * dt;
    const CellType* const cellTypes = grid.cellType.data();
    float* const verticalVelocity = grid.v.data();

    // Add gravity to v-faces (vertical velocity).
    // Only apply to faces that are adjacent to at least one FLUID cell.
    // v[i,j] is the vertical face between cell (i,j-1) and (i,j).
    // Handle the two side columns separately from the SIMD interior.
    for (int j = 1; j < NY; ++j) {
        const int belowRow = (j - 1) * NX;
        const int aboveRow = j * NX;
        if (cellTypes[belowRow] == CellType::FLUID ||
            cellTypes[aboveRow] == CellType::FLUID) {
            verticalVelocity[aboveRow] += gravityStep;
        }

        if (NX > 1) {
            const int belowRight = belowRow + NX - 1;
            const int aboveRight = aboveRow + NX - 1;
            if (cellTypes[belowRight] == CellType::FLUID ||
                cellTypes[aboveRight] == CellType::FLUID) {
                verticalVelocity[aboveRight] += gravityStep;
            }
        }
    }

    auto applyGravityRow = [&](int j) {
#ifndef FLUID_DISABLE_SIMD
        #pragma omp simd
#endif
        for (int i = 1; i < NX - 1; ++i) {
            const int cellBelow = (j - 1) * NX + i;
            const int cellAbove = j * NX + i;
            const bool apply = (cellTypes[cellBelow] == CellType::FLUID) |
                               (cellTypes[cellAbove] == CellType::FLUID);
            const int face = j * NX + i;
            verticalVelocity[face] += gravityStep * static_cast<float>(apply);
        }
    };

    AMDAHL_NEXT_ELIGIBLE(profile, gravityInterior, gridParallelWork(NX, NY));
    if (shouldParallelizeGrid(NX, NY)) {
        #pragma omp parallel for schedule(static)
        for (int j = 1; j < NY; ++j) {
            applyGravityRow(j);
        }
    } else {
        for (int j = 1; j < NY; ++j) {
            applyGravityRow(j);
        }
    }
}

// ============================================================================
// Boundary conditions
// ============================================================================

void FLIPSimulator::applyBoundaryConditions() {
    AMDAHL_SCOPE(profile, walls);
    const int NX = grid.NX;
    const int NY = grid.NY;

    // SOLID je samo vanjski okvir ćelija -> nule samo uz rub.
    // u-lica uz zidove: stupci 0, 1, NX-1, NX
#ifndef FLUID_DISABLE_SIMD
    #pragma omp simd
#endif
    for (int j = 0; j < NY; ++j) {
        grid.u[grid.uIndex(0, j)]      = 0.0f;
        grid.u[grid.uIndex(1, j)]      = 0.0f;
        grid.u[grid.uIndex(NX - 1, j)] = 0.0f;
        grid.u[grid.uIndex(NX, j)]     = 0.0f;
    }
    // v-lica uz zidove: redovi 0, 1, NY-1, NY
#ifndef FLUID_DISABLE_SIMD
    #pragma omp simd
#endif
    for (int i = 0; i < NX; ++i) {
        grid.v[grid.vIndex(i, 0)]      = 0.0f;
        grid.v[grid.vIndex(i, 1)]      = 0.0f;
        grid.v[grid.vIndex(i, NY - 1)] = 0.0f;
        grid.v[grid.vIndex(i, NY)]     = 0.0f;
    }

    // Tangencijalne brzine uz zidove (free-slip) - nepromijenjeno
#ifndef FLUID_DISABLE_SIMD
    #pragma omp simd
#endif
    for (int i = 1; i < NX; ++i) {
        grid.u[grid.uIndex(i, 0)]      = grid.u[grid.uIndex(i, 1)];
        grid.u[grid.uIndex(i, NY - 1)] = grid.u[grid.uIndex(i, NY - 2)];
    }
#ifndef FLUID_DISABLE_SIMD
    #pragma omp simd
#endif
    for (int j = 1; j < NY; ++j) {
        grid.v[grid.vIndex(0, j)]      = grid.v[grid.vIndex(1, j)];
        grid.v[grid.vIndex(NX - 1, j)] = grid.v[grid.vIndex(NX - 2, j)];
    }
}

// ============================================================================
// STAGE 4: Pressure projection
// ===========================================================================

void FLIPSimulator::solvePressure(float dt) {
    pressureSolver.solve(grid, dt);   // interno računa divergenciju prije projekcije
    if (collectDiagnostics)
        divBeforeProjection = pressureSolver.computeMaxDivergence(grid);
}

// ============================================================================
// STAGE 5: Grid to Particle (G2P)
// ============================================================================

void FLIPSimulator::gridToParticle() {
    AMDAHL_SCOPE(profile, g2pSetup);
    const float alpha = config.flipAlpha;
    const float* const u     = grid.u.data();
    const float* const v     = grid.v.data();
    const float* const uPrev = grid.uPrev.data();
    const float* const vPrev = grid.vPrev.data();
    const int numParticles = static_cast<int>(particles.size());

    auto updateParticle = [&](int i) {
        Particle& p = particles[i];

        // 2 stencila po cestici umjesto 4 punih interpolacija
        const Stencil su = makeUStencil(grid, p.x, p.y);
        const Stencil sv = makeVStencil(grid, p.x, p.y);

        const float picVx  = sampleField(u,     su);
        const float picVy  = sampleField(v,     sv);
        const float prevVx = sampleField(uPrev, su);
        const float prevVy = sampleField(vPrev, sv);

        const float flipVx = p.vx + (picVx - prevVx);
        const float flipVy = p.vy + (picVy - prevVy);

        p.vx = (1.0f - alpha) * picVx + alpha * flipVx;
        p.vy = (1.0f - alpha) * picVy + alpha * flipVy;
    };

    // Each particle reads the grid and writes only its own velocity.
    AMDAHL_NEXT_ELIGIBLE(profile, g2pLoop, particleParallelWork(numParticles));
    if (shouldParallelizeParticles(numParticles)) {
#ifdef FLUID_DISABLE_SIMD
        #pragma omp parallel for schedule(static)
#else
        #pragma omp parallel for simd schedule(static)
#endif
        for (int i = 0; i < numParticles; ++i) {
            updateParticle(i);
        }
    } else {
#ifndef FLUID_DISABLE_SIMD
        #pragma omp simd
#endif
        for (int i = 0; i < numParticles; ++i) {
            updateParticle(i);
        }
    }
}

// ============================================================================
// Bilinear interpolation of staggered velocities
// ============================================================================

float FLIPSimulator::interpolateU(float px, float py, const std::vector<float>& uField) const {
    return sampleField(uField.data(), makeUStencil(grid, px, py));
}

float FLIPSimulator::interpolateV(float px, float py, const std::vector<float>& vField) const {
    return sampleField(vField.data(), makeVStencil(grid, px, py));
}

// ============================================================================
// STAGE 6: Particle advection (RK2 midpoint)
// ============================================================================

void FLIPSimulator::updateParticlePositions(float dt) {
    AMDAHL_SCOPE(profile, advectSetup);
    // RK2 (midpoint) advekcija; interpolacija je inlinovana preko stencila.
    const float minX = config.cellSize() + config.particleRadius;
    const float maxX = config.domainWidth - config.cellSize() - config.particleRadius;
    const float minY = config.cellSize() + config.particleRadius;
    const float maxY = config.domainHeight() - config.cellSize() - config.particleRadius;
    const float halfDx = 0.5f * grid.dx;

    const float* const u = grid.u.data();
    const float* const v = grid.v.data();
    const int numParticles = static_cast<int>(particles.size());

    auto advectParticle = [&](int k) {
        Particle& p = particles[k];
        const float maxSpeed = std::max(std::fabs(p.vx), std::fabs(p.vy));
        const int substeps = std::max(1, static_cast<int>(std::ceil(maxSpeed * dt / halfDx)));
        const float subDt = dt / static_cast<float>(substeps);

        for (int substep = 0; substep < substeps; ++substep) {
            const float vx0 = sampleField(u, makeUStencil(grid, p.x, p.y));
            const float vy0 = sampleField(v, makeVStencil(grid, p.x, p.y));
            const float mx = std::max(minX, std::min(p.x + 0.5f * subDt * vx0, maxX));
            const float my = std::max(minY, std::min(p.y + 0.5f * subDt * vy0, maxY));
            const float vxm = sampleField(u, makeUStencil(grid, mx, my));
            const float vym = sampleField(v, makeVStencil(grid, mx, my));

            p.x += subDt * vxm;
            p.y += subDt * vym;

            if (p.x < minX)      { p.x = minX; p.vx = 0.0f; }
            else if (p.x > maxX) { p.x = maxX; p.vx = 0.0f; }
            if (p.y < minY)      { p.y = minY; p.vy = 0.0f; }
            else if (p.y > maxY) { p.y = maxY; p.vy = 0.0f; }
        }
    };

    // Each particle reads the grid and writes only itself.
    AMDAHL_NEXT_ELIGIBLE(profile, advectLoop, particleParallelWork(numParticles));
    if (shouldParallelizeParticles(numParticles)) {
#ifdef _OPENMP
#ifdef FLUID_DISABLE_SIMD
        #pragma omp parallel for schedule(static)
#else
        #pragma omp parallel for simd schedule(static)
#endif
        for (int k = 0; k < numParticles; ++k) {
            advectParticle(k);
        }
#else
        for (int k = 0; k < numParticles; ++k) {
            advectParticle(k);
        }
#endif
    } else {
#ifndef FLUID_DISABLE_SIMD
        #pragma omp simd
#endif
        for (int k = 0; k < numParticles; ++k) {
            advectParticle(k);
        }
    }
}

// ============================================================================
// STAGES 5+6 fused: G2P + RK2 advection in a single pass over particles
// ============================================================================

void FLIPSimulator::gridToParticleAndAdvect(float dt) {
    AMDAHL_SCOPE(profile, fusedSetup);
    const float alpha = config.flipAlpha;
    const float minX = config.cellSize() + config.particleRadius;
    const float maxX = config.domainWidth - config.cellSize() - config.particleRadius;
    const float minY = minX;
    const float maxY = config.domainHeight() - config.cellSize() - config.particleRadius;
    const float halfDx = 0.5f * grid.dx;

    const float* const u     = grid.u.data();
    const float* const v     = grid.v.data();
    const float* const uPrev = grid.uPrev.data();
    const float* const vPrev = grid.vPrev.data();
    const int numParticles = static_cast<int>(particles.size());

    auto process = [&](int k) {
        Particle& p = particles[k];

        const Stencil su = makeUStencil(grid, p.x, p.y);
        const Stencil sv = makeVStencil(grid, p.x, p.y);
        const float picVx  = sampleField(u,     su);
        const float picVy  = sampleField(v,     sv);
        const float prevVx = sampleField(uPrev, su);
        const float prevVy = sampleField(vPrev, sv);
        const float flipVx = p.vx + (picVx - prevVx);
        const float flipVy = p.vy + (picVy - prevVy);
        p.vx = (1.0f - alpha) * picVx + alpha * flipVx;
        p.vy = (1.0f - alpha) * picVy + alpha * flipVy;

        // RK2 advekcija; u podkoraku 0 pozicija se nije promijenila, pa je prvi
        // uzorak brzine isti kao picVx/picVy.
        const float maxSpeed = std::max(std::fabs(p.vx), std::fabs(p.vy));
        const int substeps = std::max(1, static_cast<int>(std::ceil(maxSpeed * dt / halfDx)));
        const float subDt = dt / static_cast<float>(substeps);

        for (int s = 0; s < substeps; ++s) {
            const float vx0 = (s == 0) ? picVx : sampleField(u, makeUStencil(grid, p.x, p.y));
            const float vy0 = (s == 0) ? picVy : sampleField(v, makeVStencil(grid, p.x, p.y));
            const float mx = std::max(minX, std::min(p.x + 0.5f * subDt * vx0, maxX));
            const float my = std::max(minY, std::min(p.y + 0.5f * subDt * vy0, maxY));
            const float vxm = sampleField(u, makeUStencil(grid, mx, my));
            const float vym = sampleField(v, makeVStencil(grid, mx, my));
            p.x += subDt * vxm;
            p.y += subDt * vym;
            if (p.x < minX)      { p.x = minX; p.vx = 0.0f; }
            else if (p.x > maxX) { p.x = maxX; p.vx = 0.0f; }
            if (p.y < minY)      { p.y = minY; p.vy = 0.0f; }
            else if (p.y > maxY) { p.y = maxY; p.vy = 0.0f; }
        }
    };

    AMDAHL_NEXT_ELIGIBLE(profile, fusedLoop, particleParallelWork(numParticles));
#ifdef _OPENMP
    if (shouldParallelizeParticles(numParticles)) {
#ifdef FLUID_DISABLE_SIMD
        #pragma omp parallel for schedule(static)
#else
        #pragma omp parallel for simd schedule(static)
#endif
        for (int k = 0; k < numParticles; ++k) process(k);
    } else {
#ifndef FLUID_DISABLE_SIMD
        #pragma omp simd
#endif
        for (int k = 0; k < numParticles; ++k) process(k);
    }
#else
#ifndef FLUID_DISABLE_SIMD
    #pragma omp simd
#endif
    for (int k = 0; k < numParticles; ++k) process(k);
#endif
}

// ============================================================================
// Collision handling
// ============================================================================

void FLIPSimulator::handleCollisions() {
    float dx = grid.dx;
    float domW = config.domainWidth;
    float domH = config.domainHeight();

    // Boundary clearance: particle should stay at least one solid cell + radius away
    float minX = dx + config.particleRadius;
    float maxX = domW - dx - config.particleRadius;
    float minY = dx + config.particleRadius;
    float maxY = domH - dx - config.particleRadius;

    for (auto& p : particles) {
        // Left wall
        if (p.x < minX) {
            p.x = minX;
            if (p.vx < 0.0f) p.vx = 0.0f;
        }
        // Right wall
        if (p.x > maxX) {
            p.x = maxX;
            if (p.vx > 0.0f) p.vx = 0.0f;
        }
        // Bottom wall
        if (p.y < minY) {
            p.y = minY;
            if (p.vy < 0.0f) p.vy = 0.0f;
        }
        // Top wall
        if (p.y > maxY) {
            p.y = maxY;
            if (p.vy > 0.0f) p.vy = 0.0f;
        }
    }
}

// ============================================================================
// File output
// ============================================================================

void FLIPSimulator::writeParticleData(int stepNumber) const {
    std::ostringstream filename;
    filename << config.outputDir << "/particles_"
             << std::setw(5) << std::setfill('0') << stepNumber << ".csv";

    std::ofstream file(filename.str());
    if (!file.is_open()) {
        std::cerr << "[Warning] Could not open " << filename.str() << " for writing." << std::endl;
        return;
    }

    file << "x,y,vx,vy\n";
    file << std::fixed << std::setprecision(6);
    for (const auto& p : particles) {
        file << p.x << "," << p.y << "," << p.vx << "," << p.vy << "\n";
    }
}