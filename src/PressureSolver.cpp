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

#include <cmath>
#include <algorithm>
#include <iostream>
#include <iomanip>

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
    int NX = grid.NX;
    int NY = grid.NY;
    float invDx = grid.invDx;

    #pragma omp parallel for schedule(static)
    for (int j = 0; j < NY; ++j) {
        for (int i = 0; i < NX; ++i) {
            int idx = grid.cellIndex(i, j);
            if (grid.cellType[idx] == CellType::FLUID) {
                float uRight = grid.u[grid.uIndex(i + 1, j)];
                float uLeft  = grid.u[grid.uIndex(i, j)];
                float vTop   = grid.v[grid.vIndex(i, j + 1)];
                float vBot   = grid.v[grid.vIndex(i, j)];
                grid.divergence[idx] = (uRight - uLeft + vTop - vBot) * invDx;
            } else {
                grid.divergence[idx] = 0.0f;
            }
        }
    }
}

// ============================================================================
// Jacobi pressure solve
// ============================================================================

void PressureSolver::solve(Grid& grid, float dt) const {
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

    // Jedna parallel regija za cijelo rjesavanje: niti se pokrecu jednom, ne u svakoj iteraciji
    #pragma omp parallel
    {
        // Svaka nit ima svoje lokalne pokazivace i svaka radi isti swap,
        // pa su svi uvijek uskladjeni
        float* pOld = pA;
        float* pNew = pB;

        for (int iter = 0; iter < maxIterations; ++iter) {
            #pragma omp for schedule(static)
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

                #pragma omp for schedule(static) reduction(max:maxDelta,maxP,maxRes,maxRhs)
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

    // Zadnja iteracija je uvijek provjera, pa je itersDone tacan broj iteracija.
    // Nakon n swapova najnoviji rezultat je u pB ako je n neparan, inace u pA.
    if (itersDone > 0) lastIterations = itersDone;
    float* pResult = (itersDone % 2 == 1) ? pB : pA;

    std::copy(pResult, pResult + grid.pressure.size(), grid.pressure.begin());
    applyPressureGradient(grid, dt);
}

// ============================================================================
// Pressure gradient velocity correction
// ============================================================================

void PressureSolver::applyPressureGradient(Grid& grid, float dt) const {
    int NX = grid.NX;
    int NY = grid.NY;
    float dx = grid.dx;

    // Correction scale: dt / (ρ * dx)
    float gradScale = dt / (density * dx);

    // Correct u-velocities at interior vertical faces
    // u[i,j] is between cell (i-1,j) and (i,j)
    #pragma omp parallel for schedule(static)
    for (int j = 1; j < NY - 1; ++j) {
        for (int i = 1; i < NX; ++i) {
            int leftCell  = grid.cellIndex(i - 1, j);
            int rightCell = grid.cellIndex(i, j);

            // Only correct if at least one adjacent cell is FLUID
            // and neither is SOLID (boundary conditions handle SOLID faces)
            if (grid.cellType[leftCell] == CellType::SOLID ||
                grid.cellType[rightCell] == CellType::SOLID) {
                continue;
            }
            if (grid.cellType[leftCell] == CellType::FLUID ||
                grid.cellType[rightCell] == CellType::FLUID) {
                float pRight = grid.pressure[rightCell];
                float pLeft  = grid.pressure[leftCell];
                grid.u[grid.uIndex(i, j)] -= gradScale * (pRight - pLeft);
            }
        }
    }

    // Correct v-velocities at interior horizontal faces
    // v[i,j] is between cell (i,j-1) and (i,j)
    #pragma omp parallel for schedule(static)
    for (int j = 1; j < NY; ++j) {
        for (int i = 1; i < NX - 1; ++i) {
            int belowCell = grid.cellIndex(i, j - 1);
            int aboveCell = grid.cellIndex(i, j);

            if (grid.cellType[belowCell] == CellType::SOLID ||
                grid.cellType[aboveCell] == CellType::SOLID) {
                continue;
            }
            if (grid.cellType[belowCell] == CellType::FLUID ||
                grid.cellType[aboveCell] == CellType::FLUID) {
                float pAbove = grid.pressure[aboveCell];
                float pBelow = grid.pressure[belowCell];
                grid.v[grid.vIndex(i, j)] -= gradScale * (pAbove - pBelow);
            }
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

    #pragma omp parallel for schedule(static) reduction(max:maxDiv)
    for (int j = 0; j < NY; ++j) {
        for (int i = 0; i < NX; ++i) {
            int idx = grid.cellIndex(i, j);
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

    #pragma omp parallel for schedule(static) reduction(+:sumDiv,count)
    for (int j = 0; j < NY; ++j) {
        for (int i = 0; i < NX; ++i) {
            int idx = grid.cellIndex(i, j);
            if (grid.cellType[idx] == CellType::FLUID) {
                sumDiv += std::fabs(grid.divergence[idx]);
                count++;
            }
        }
    }
    return (count > 0) ? (sumDiv / static_cast<float>(count)) : 0.0f;
}