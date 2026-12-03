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
                initialResidual(0.0f), residualRatio(0.0f),
                checkInterval(10)
{
}

PressureSolver::PressureSolver(int maxIter, float rho, float convergenceTolerance)
        : maxIterations(maxIter), density(rho), tolerance(convergenceTolerance),
                lastIterations(0), lastResidual(0.0f), lastPressureDelta(0.0f),
                initialResidual(0.0f), residualRatio(0.0f),
                checkInterval(10)
{
}

// ============================================================================
// Divergence computation
// ============================================================================

void PressureSolver::computeDivergence(Grid& grid) const {
    int NX = grid.NX;
    int NY = grid.NY;
    float invDx = grid.invDx;

    for (int j = 0; j < NY; ++j) {
        for (int i = 0; i < NX; ++i) {
            int idx = grid.cellIndex(i, j);
            if (grid.cellType[idx] == CellType::FLUID) {
                // Divergence = (u_right - u_left + v_top - v_bottom) / dx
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

    computeDivergence(grid);

    float scale = dx * dx * density / dt;

    // A3: red-black Gauss-Seidel radi in-place nad grid.pressure
    // (pressureOld/pressureNew se vise ne koriste).
    std::fill(grid.pressure.begin(), grid.pressure.end(), 0.0f);

    lastIterations = maxIterations;
    lastResidual = 0.0f;
    lastPressureDelta = 0.0f;
    initialResidual = 0.0f;
    residualRatio = 0.0f;

    for (int c = 0; c < 2; ++c) {
        colorIdx[c].clear();
        colorDiag[c].clear();
        colorRhs[c].clear();
    }

    for (int j = 1; j < NY - 1; ++j) {
        for (int i = 1; i < NX - 1; ++i) {
            const int idx = grid.cellIndex(i, j);
            if (grid.cellType[idx] != CellType::FLUID) continue;

            const float rhs = scale * grid.divergence[idx];
            initialResidual = std::max(initialResidual, std::fabs(rhs));

            const int n = (grid.cellType[idx - 1]  != CellType::SOLID)
                        + (grid.cellType[idx + 1]  != CellType::SOLID)
                        + (grid.cellType[idx - NX] != CellType::SOLID)
                        + (grid.cellType[idx + NX] != CellType::SOLID);
            if (n == 0) continue;

            const int c = (i + j) & 1;       // 0 = "crvene", 1 = "crne"
            colorIdx[c].push_back(idx);
            colorDiag[c].push_back(static_cast<float>(n));
            colorRhs[c].push_back(rhs);
        }
    }

    float* p = grid.pressure.data();
    const int interval = std::max(1, checkInterval);

    for (int iter = 0; iter < maxIterations; ++iter) {
        const bool doCheck = ((iter + 1) % interval == 0) || (iter == maxIterations - 1);
        float maxDelta = 0.0f;

        // Prvo sve crvene, pa sve crne. Unutar jedne boje su celije nezavisne
        // (zato ce se ova petlja na Danu 5 moci paralelizirati s OpenMP).
        for (int c = 0; c < 2; ++c) {
            const int n = static_cast<int>(colorIdx[c].size());
            for (int k = 0; k < n; ++k) {
                const int idx = colorIdx[c][k];
                const float sumP = p[idx - 1] + p[idx + 1] + p[idx - NX] + p[idx + NX];
                const float pNew = (sumP - colorRhs[c][k]) / colorDiag[c][k];
                if (doCheck) maxDelta = std::max(maxDelta, std::fabs(pNew - p[idx]));
                p[idx] = pNew;
            }
        }
        lastIterations = iter + 1;

        if (doCheck) {
            float maxPressure = 0.0f;
            float maxPoissonResidual = 0.0f;
            float maxRhs = 0.0f;
            for (int c = 0; c < 2; ++c) {
                const int n = static_cast<int>(colorIdx[c].size());
                for (int k = 0; k < n; ++k) {
                    const int idx = colorIdx[c][k];
                    maxPressure = std::max(maxPressure, std::fabs(p[idx]));
                    const float nb = p[idx - 1] + p[idx + 1] + p[idx - NX] + p[idx + NX];
                    const float residual = nb - colorDiag[c][k] * p[idx] - colorRhs[c][k];
                    maxPoissonResidual = std::max(maxPoissonResidual, std::fabs(residual));
                    maxRhs = std::max(maxRhs, std::fabs(colorRhs[c][k]));
                }
            }
            lastPressureDelta = maxDelta;
            lastResidual = maxPoissonResidual;
            residualRatio = initialResidual > 0.0f
                ? lastResidual / initialResidual : 0.0f;
            if (maxDelta <= tolerance * std::max(1.0f, maxPressure) &&
                maxPoissonResidual <= tolerance * std::max(1.0f, maxRhs)) {
                break;
            }
        }
    }

    // Rezultat je vec u grid.pressure (nema kopiranja iz pressureOld)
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