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
    const int checkEvery = 10;

    computeDivergence(grid);

    float scale = dx * dx * density / dt;

    std::fill(grid.pressureOld.begin(), grid.pressureOld.end(), 0.0f);

    lastIterations = maxIterations;
    lastResidual = 0.0f;
    lastPressureDelta = 0.0f;
    initialResidual = 0.0f;
    residualRatio = 0.0f;

    for (int c = 0; c < 2; ++c) {
        colorIdx[c].clear();
        colorRhs[c].clear();
        colorN[c].clear();
    }
    float maxRhsAll = 0.0f;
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
            int c = (i + j) & 1;
            colorIdx[c].push_back(idx);
            colorRhs[c].push_back(r);
            colorN[c].push_back(static_cast<float>(n));
            maxRhsAll = std::max(maxRhsAll, std::fabs(r));
        }
    }
    initialResidual = maxRhsAll;

    float* p = grid.pressureOld.data();

    for (int iter = 0; iter < maxIterations; ++iter) {
        for (int c = 0; c < 2; ++c) {
            const int cnt = static_cast<int>(colorIdx[c].size());
            for (int k = 0; k < cnt; ++k) {
                int idx = colorIdx[c][k];
                float sumP = p[idx - 1] + p[idx + 1] + p[idx - NX] + p[idx + NX];
                p[idx] = (sumP - colorRhs[c][k]) / colorN[c][k];
            }
        }

        lastIterations = iter + 1;
        bool doCheck = ((iter + 1) % checkEvery == 0) || (iter + 1 == maxIterations);
        if (doCheck) {
            float maxRes = 0.0f;
            for (int c = 0; c < 2; ++c) {
                const int cnt = static_cast<int>(colorIdx[c].size());
                for (int k = 0; k < cnt; ++k) {
                    int idx = colorIdx[c][k];
                    float nb = p[idx - 1] + p[idx + 1] + p[idx - NX] + p[idx + NX];
                    maxRes = std::max(maxRes, std::fabs(nb - colorN[c][k] * p[idx] - colorRhs[c][k]));
                }
            }
            lastResidual = maxRes;
            residualRatio = initialResidual > 0.0f ? lastResidual / initialResidual : 0.0f;
            if (maxRes <= tolerance * std::max(1.0f, maxRhsAll)) break;
        }
    }

    std::copy(grid.pressureOld.begin(), grid.pressureOld.end(), grid.pressure.begin());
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