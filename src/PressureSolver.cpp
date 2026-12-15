/**
 * @file PressureSolver.cpp
 * @brief Jacobi-based pressure solver for the incompressible Navier-Stokes equations.
 *
 * Solves the pressure Poisson equation on the MAC grid:
 *
 *   ∇²p = (ρ / dt) * ∇·u
 *
 * In discrete form for cell (i,j):
 *
 *   Σ_neighbors (p_neighbor - p_center) = (dx² * ρ / dt) * div(i,j)
 *
 * where the sum is over non-solid neighbors, and:
 *   - AIR neighbors contribute p = 0 (atmospheric pressure).
 *   - FLUID neighbors contribute their unknown pressure.
 *   - SOLID neighbors are excluded from the sum (no flow through walls).
 *
 * The Jacobi update for cell (i,j):
 *
 *   p_new(i,j) = (Σ p_old(neighbor) - scale * div(i,j)) / numNeighbors
 *
 * where scale = dx² * ρ / dt, the sum adds the pressure of FLUID neighbors
 * only (AIR adds 0), and numNeighbors counts all non-solid neighbors
 * (FLUID and AIR).
 *
 * After convergence, velocities are corrected:
 *   u(i,j) -= (dt / (ρ * dx)) * (p(i,j) - p(i-1,j))
 *   v(i,j) -= (dt / (ρ * dx)) * (p(i,j) - p(i,j-1))
 */

#include "PressureSolver.hpp"
#include "AmdahlProfile.hpp"

#include <cmath>
#include <algorithm>
#include <iostream>
#include <iomanip>

#ifdef _OPENMP
#include <omp.h>
#endif

namespace {

constexpr std::size_t kMinParallelGridCells = 262144;
// Jacobi synchronizes after every iteration, so it needs a larger active set.
constexpr int kMinParallelPressureCells = 65536;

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

[[maybe_unused]] bool pressureParallelWork(int activeCells) {
    return activeCells >= kMinParallelPressureCells;
}

bool shouldParallelizePressure(int activeCells) {
#ifdef _OPENMP
    return pressureParallelWork(activeCells) && omp_get_max_threads() > 1;
#else
    (void)activeCells;
    return false;
#endif
}

}

PressureSolver::PressureSolver()
        : maxIterations(100), density(1000.0f), tolerance(1.0e-4f),
                lastIterations(0), lastResidual(0.0f), lastPressureDelta(0.0f),
                initialResidual(0.0f), residualRatio(0.0f)
{
}

PressureSolver::PressureSolver(int maxIter, float rho, float convergenceTolerance)
        : maxIterations(maxIter), density(rho), tolerance(convergenceTolerance),
                lastIterations(0), lastResidual(0.0f), lastPressureDelta(0.0f),
                initialResidual(0.0f), residualRatio(0.0f)
{
}

// ============================================================================
// Divergence computation
// ============================================================================

void PressureSolver::computeDivergence(Grid& grid) const {
    AMDAHL_SCOPE(profile, divergenceEdge);
    const int NX = grid.NX;
    const int NY = grid.NY;
    const float invDx = grid.invDx;
    const CellType* const cellTypes = grid.cellType.data();
    const float* const uVelocity = grid.u.data();
    const float* const vVelocity = grid.v.data();
    float* const divergenceField = grid.divergence.data();

    // The outer cell ring is SOLID; its divergence is always zero.
    for (int i = 0; i < NX; ++i) {
        divergenceField[i] = 0.0f;
        if (NY > 1) divergenceField[(NY - 1) * NX + i] = 0.0f;
    }
    for (int j = 1; j < NY - 1; ++j) {
        divergenceField[j * NX] = 0.0f;
        if (NX > 1) divergenceField[j * NX + NX - 1] = 0.0f;
    }

    auto computeRow = [&](int j) {
        const int cellRow = j * NX;
        const int uRow = j * (NX + 1);
        const int vRow = j * NX;
        const int vTopRow = vRow + NX;
#ifndef FLUID_DISABLE_SIMD
        #pragma omp simd
#endif
        for (int i = 1; i < NX - 1; ++i) {
            const int idx = cellRow + i;
            const float uRight = uVelocity[uRow + i + 1];
            const float uLeft  = uVelocity[uRow + i];
            const float vTop   = vVelocity[vTopRow + i];
            const float vBot   = vVelocity[vRow + i];
            divergenceField[idx] = (uRight - uLeft + vTop - vBot) * invDx;
        }
#ifndef FLUID_DISABLE_SIMD
        #pragma omp simd
#endif
        for (int i = 1; i < NX - 1; ++i) {
            const int idx = cellRow + i;
            const float fluidMask =
                static_cast<float>(cellTypes[idx] == CellType::FLUID);
            divergenceField[idx] *= fluidMask;
        }
    };

    AMDAHL_NEXT_ELIGIBLE(profile, divergenceInterior, gridParallelWork(NX, NY));
    if (shouldParallelizeGrid(NX, NY)) {
        #pragma omp parallel for schedule(static)
        for (int j = 1; j < NY - 1; ++j) {
            computeRow(j);
        }
    } else {
        for (int j = 1; j < NY - 1; ++j) {
            computeRow(j);
        }
    }
}

// ============================================================================
// Jacobi pressure solve
// ============================================================================

void PressureSolver::solve(Grid& grid, float dt) const {
    AMDAHL_SCOPE(profile, pressureSetup);
    int NX = grid.NX;
    int NY = grid.NY;
    float dx = grid.dx;
    const int checkEvery = 10;

    computeDivergence(grid);

    float scale = dx * dx * density / dt;

    std::fill(grid.pressureOld.begin(), grid.pressureOld.end(), 0.0f);
    std::fill(grid.pressureNew.begin(), grid.pressureNew.end(), 0.0f);

    lastIterations = maxIterations;
    lastResidual = 0.0f;
    lastPressureDelta = 0.0f;
    initialResidual = 0.0f;
    residualRatio = 0.0f;
    lastConverged = false;

    AMDAHL_NEXT(profile, pressureActive);
    fluidIdx.clear();
    rhs.clear();
    nNb.clear();
    for (int j = 1; j < NY - 1; ++j) {
        for (int i = 1; i < NX - 1; ++i) {
            int idx = grid.cellIndex(i, j);
            if (grid.cellType[idx] != CellType::FLUID) continue;
            int n = 0;
            if (grid.cellType[idx - 1]  != CellType::SOLID) ++n;
            if (grid.cellType[idx + 1]  != CellType::SOLID) ++n;
            if (grid.cellType[idx - NX] != CellType::SOLID) ++n;
            if (grid.cellType[idx + NX] != CellType::SOLID) ++n;
            if (n == 0) continue;
            float r = scale * grid.divergence[idx];
            fluidIdx.push_back(idx);
            rhs.push_back(r);
            nNb.push_back(static_cast<float>(n));
            initialResidual = std::max(initialResidual, std::fabs(r));
        }
    }

    float* pA = grid.pressureOld.data();
    float* pB = grid.pressureNew.data();
    const int count = static_cast<int>(fluidIdx.size());

    // Podaci dijeljeni medju nitima (pisu se samo u omp single ili reduction)
    float maxDelta = 0.0f, maxP = 0.0f, maxRes = 0.0f, maxRhs = 0.0f;
    bool done = false;
    int itersDone = 0;

    AMDAHL_NEXT(profile, jacobiControl);
    if (shouldParallelizePressure(count)) {
        // Keep one team for all Jacobi iterations to amortize team startup.
        #pragma omp parallel
        {
            float* pOld = pA;
            float* pNew = pB;

            for (int iter = 0; iter < maxIterations; ++iter) {
#ifdef FLUID_DISABLE_SIMD
                #pragma omp for schedule(static)
#else
                #pragma omp for simd schedule(static)
#endif
                for (int k = 0; k < count; ++k) {
                    int idx = fluidIdx[k];
                    float sumP = pOld[idx - 1] + pOld[idx + 1] + pOld[idx - NX] + pOld[idx + NX];
                    pNew[idx] = (sumP - rhs[k]) / nNb[k];
                }   // implicitna barijera

                const bool doCheck = ((iter + 1) % checkEvery == 0) || (iter + 1 == maxIterations);

                if (doCheck) {
                    #pragma omp single
                    {
                        maxDelta = 0.0f; maxP = 0.0f; maxRes = 0.0f; maxRhs = 0.0f;
                    }   // barijera: reset je gotov prije redukcije

#ifdef FLUID_DISABLE_SIMD
                    #pragma omp for schedule(static) reduction(max:maxDelta,maxP,maxRes,maxRhs)
#else
                    #pragma omp for simd schedule(static) reduction(max:maxDelta,maxP,maxRes,maxRhs)
#endif
                    for (int k = 0; k < count; ++k) {
                        int idx = fluidIdx[k];
                        float p = pNew[idx];
                        float nb = pNew[idx - 1] + pNew[idx + 1] + pNew[idx - NX] + pNew[idx + NX];
                        maxDelta = std::max(maxDelta, std::fabs(p - pOld[idx]));
                        maxP = std::max(maxP, std::fabs(p));
                        maxRes = std::max(maxRes, std::fabs(nb - nNb[k] * p - rhs[k]));
                        maxRhs = std::max(maxRhs, std::fabs(rhs[k]));
                    }   // barijera: redukcija je gotova

                    #pragma omp single
                    {
                        lastPressureDelta = maxDelta;
                        lastResidual = maxRes;
                        residualRatio = initialResidual > 0.0f ? lastResidual / initialResidual : 0.0f;
                        done = maxDelta <= tolerance * std::max(1.0f, maxP) &&
                               maxRes <= tolerance * std::max(1.0f, maxRhs);
                        itersDone = iter + 1;
                    }   // barijera: sve niti vide isti 'done'
                }

                std::swap(pOld, pNew);
                if (doCheck && done) break;   // sve niti izlaze u istoj iteraciji
            }
        }
    } else {
        float* pOld = pA;
        float* pNew = pB;

        for (int iter = 0; iter < maxIterations; ++iter) {
            AMDAHL_NEXT_ELIGIBLE(profile, jacobiUpdate, pressureParallelWork(count));
#ifndef FLUID_DISABLE_SIMD
            #pragma omp simd
#endif
            for (int k = 0; k < count; ++k) {
                int idx = fluidIdx[k];
                float sumP = pOld[idx - 1] + pOld[idx + 1] + pOld[idx - NX] + pOld[idx + NX];
                pNew[idx] = (sumP - rhs[k]) / nNb[k];
            }

            AMDAHL_NEXT(profile, jacobiControl);
            const bool doCheck = ((iter + 1) % checkEvery == 0) || (iter + 1 == maxIterations);

            if (doCheck) {
                maxDelta = 0.0f; maxP = 0.0f; maxRes = 0.0f; maxRhs = 0.0f;
                AMDAHL_NEXT_ELIGIBLE(profile, jacobiResidual, pressureParallelWork(count));
#ifndef FLUID_DISABLE_SIMD
                #pragma omp simd reduction(max:maxDelta,maxP,maxRes,maxRhs)
#endif
                for (int k = 0; k < count; ++k) {
                    int idx = fluidIdx[k];
                    float p = pNew[idx];
                    float nb = pNew[idx - 1] + pNew[idx + 1] + pNew[idx - NX] + pNew[idx + NX];
                    maxDelta = std::max(maxDelta, std::fabs(p - pOld[idx]));
                    maxP = std::max(maxP, std::fabs(p));
                    maxRes = std::max(maxRes, std::fabs(nb - nNb[k] * p - rhs[k]));
                    maxRhs = std::max(maxRhs, std::fabs(rhs[k]));
                }

                AMDAHL_NEXT(profile, jacobiControl);
                lastPressureDelta = maxDelta;
                lastResidual = maxRes;
                residualRatio = initialResidual > 0.0f ? lastResidual / initialResidual : 0.0f;
                done = maxDelta <= tolerance * std::max(1.0f, maxP) &&
                       maxRes <= tolerance * std::max(1.0f, maxRhs);
                itersDone = iter + 1;
            }

            std::swap(pOld, pNew);
            if (doCheck && done) break;   // sve niti izlaze u istoj iteraciji
        }
    }

    // Zadnja iteracija je uvijek provjera, pa je itersDone tacan broj iteracija.
    // Nakon n swapova najnoviji rezultat je u pB ako je n neparan, inace u pA.
    if (itersDone > 0) lastIterations = itersDone;
    lastConverged = done;
    float* pResult = (itersDone % 2 == 1) ? pB : pA;

    AMDAHL_PRESSURE(count, itersDone, checkEvery, pressureParallelWork(count));
    AMDAHL_NEXT(profile, pressureCopy);
    std::copy(pResult, pResult + grid.pressure.size(), grid.pressure.begin());
    applyPressureGradient(grid, dt);
}

// ============================================================================
// Pressure gradient velocity correction
// ============================================================================

void PressureSolver::applyPressureGradient(Grid& grid, float dt) const {
    AMDAHL_SCOPE(profile, gradientEdge);
    const int NX = grid.NX;
    const int NY = grid.NY;
    const float dx = grid.dx;
    const CellType* const cellTypes = grid.cellType.data();
    const float* const pressure = grid.pressure.data();
    float* const uVelocity = grid.u.data();
    float* const vVelocity = grid.v.data();

    // Correction scale: dt / (ρ * dx)
    const float gradScale = dt / (density * dx);

    const auto correctUFace = [&](int i, int j) {
        const int leftCell = grid.cellIndex(i - 1, j);
        const int rightCell = grid.cellIndex(i, j);
        if (grid.cellType[leftCell] == CellType::SOLID ||
            grid.cellType[rightCell] == CellType::SOLID) {
            return;
        }
        if (grid.cellType[leftCell] == CellType::FLUID ||
            grid.cellType[rightCell] == CellType::FLUID) {
            const float pRight = grid.pressure[rightCell];
            const float pLeft = grid.pressure[leftCell];
            grid.u[grid.uIndex(i, j)] -= gradScale * (pRight - pLeft);
        }
    };

    const auto correctVFace = [&](int i, int j) {
        const int belowCell = grid.cellIndex(i, j - 1);
        const int aboveCell = grid.cellIndex(i, j);
        if (grid.cellType[belowCell] == CellType::SOLID ||
            grid.cellType[aboveCell] == CellType::SOLID) {
            return;
        }
        if (grid.cellType[belowCell] == CellType::FLUID ||
            grid.cellType[aboveCell] == CellType::FLUID) {
            const float pAbove = grid.pressure[aboveCell];
            const float pBelow = grid.pressure[belowCell];
            grid.v[grid.vIndex(i, j)] -= gradScale * (pAbove - pBelow);
        }
    };

    // Keep perimeter-adjacent faces on the scalar path.
    for (int j = 1; j < NY - 1; ++j) {
        if (NX > 1) {
            correctUFace(1, j);
            if (NX > 2) correctUFace(NX - 1, j);
        }
    }
    if (NY > 2) {
        for (int i = 2; i < NX - 1; ++i) {
            correctUFace(i, 1);
            if (NY > 3) correctUFace(i, NY - 2);
        }
    }

    auto correctURow = [&](int j) {
        const int cellRow = j * NX;
        const int uRow = j * (NX + 1);
#ifndef FLUID_DISABLE_SIMD
        #pragma omp simd
#endif
        for (int i = 2; i < NX - 1; ++i) {
            const int leftCell = cellRow + i - 1;
            const int rightCell = cellRow + i;
            const CellType leftType = cellTypes[leftCell];
            const CellType rightType = cellTypes[rightCell];
            const bool update = (leftType != CellType::SOLID) &
                                (rightType != CellType::SOLID) &
                                ((leftType == CellType::FLUID) |
                                 (rightType == CellType::FLUID));
            const int face = uRow + i;
            const float correction =
                gradScale * (pressure[rightCell] - pressure[leftCell]);
            uVelocity[face] = uVelocity[face] -
                correction * static_cast<float>(update);
        }
    };

    AMDAHL_NEXT_ELIGIBLE(profile, gradientInterior, gridParallelWork(NX, NY));
    if (shouldParallelizeGrid(NX, NY)) {
        #pragma omp parallel for schedule(static)
        for (int j = 2; j < NY - 2; ++j) {
            correctURow(j);
        }
    } else {
        for (int j = 2; j < NY - 2; ++j) {
            correctURow(j);
        }
    }

    AMDAHL_NEXT(profile, gradientEdge);
    for (int i = 1; i < NX - 1; ++i) {
        if (NY > 1) correctVFace(i, 1);
        if (NY > 2) correctVFace(i, NY - 1);
    }
    for (int j = 2; j < NY - 1; ++j) {
        correctVFace(1, j);
        if (NX > 3) correctVFace(NX - 2, j);
    }

    auto correctVRow = [&](int j) {
        const int cellBelowRow = (j - 1) * NX;
        const int cellAboveRow = j * NX;
        const int vRow = j * NX;
#ifndef FLUID_DISABLE_SIMD
        #pragma omp simd
#endif
        for (int i = 2; i < NX - 2; ++i) {
            const int belowCell = cellBelowRow + i;
            const int aboveCell = cellAboveRow + i;
            const CellType belowType = cellTypes[belowCell];
            const CellType aboveType = cellTypes[aboveCell];
            const bool update = (belowType != CellType::SOLID) &
                                (aboveType != CellType::SOLID) &
                                ((belowType == CellType::FLUID) |
                                 (aboveType == CellType::FLUID));
            const int face = vRow + i;
            const float correction =
                gradScale * (pressure[aboveCell] - pressure[belowCell]);
            vVelocity[face] = vVelocity[face] -
                correction * static_cast<float>(update);
        }
    };

    AMDAHL_NEXT_ELIGIBLE(profile, gradientInterior, gridParallelWork(NX, NY));
    if (shouldParallelizeGrid(NX, NY)) {
        #pragma omp parallel for schedule(static)
        for (int j = 2; j < NY - 1; ++j) {
            correctVRow(j);
        }
    } else {
        for (int j = 2; j < NY - 1; ++j) {
            correctVRow(j);
        }
    }
}

// ============================================================================
// Divergence metrics
// ============================================================================

float PressureSolver::computeMaxDivergence(const Grid& grid) const {
    float maxDiv = 0.0f;
    int NX = grid.NX;
    int NY = grid.NY;

    if (shouldParallelizeGrid(NX, NY)) {
#ifdef FLUID_DISABLE_SIMD
        #pragma omp parallel for schedule(static) reduction(max:maxDiv)
#else
        #pragma omp parallel for simd schedule(static) reduction(max:maxDiv)
#endif
        for (int idx = 0; idx < NX * NY; ++idx) {
            if (grid.cellType[idx] == CellType::FLUID) {
                float d = std::fabs(grid.divergence[idx]);
                if (d > maxDiv) maxDiv = d;
            }
        }
    } else {
#ifndef FLUID_DISABLE_SIMD
        #pragma omp simd reduction(max:maxDiv)
#endif
        for (int idx = 0; idx < NX * NY; ++idx) {
            if (grid.cellType[idx] == CellType::FLUID) {
                float d = std::fabs(grid.divergence[idx]);
                if (d > maxDiv) maxDiv = d;
            }
        }
    }
    return maxDiv;
}

float PressureSolver::computeAvgDivergence(const Grid& grid) const {
    float sumDiv = 0.0f;
    int count = 0;
    int NX = grid.NX;
    int NY = grid.NY;

    if (shouldParallelizeGrid(NX, NY)) {
#ifdef FLUID_DISABLE_SIMD
        #pragma omp parallel for schedule(static) reduction(+:sumDiv,count)
#else
        #pragma omp parallel for simd schedule(static) reduction(+:sumDiv,count)
#endif
        for (int idx = 0; idx < NX * NY; ++idx) {
            if (grid.cellType[idx] == CellType::FLUID) {
                sumDiv += std::fabs(grid.divergence[idx]);
                count++;
            }
        }
    } else {
#ifndef FLUID_DISABLE_SIMD
        #pragma omp simd reduction(+:sumDiv,count)
#endif
        for (int idx = 0; idx < NX * NY; ++idx) {
            if (grid.cellType[idx] == CellType::FLUID) {
                sumDiv += std::fabs(grid.divergence[idx]);
                count++;
            }
        }
    }
    return (count > 0) ? (sumDiv / static_cast<float>(count)) : 0.0f;
}