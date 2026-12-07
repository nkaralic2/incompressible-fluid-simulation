#pragma once

#include "Benchmark.hpp"

#include <filesystem>

Benchmark runBenchmarked(SimConfig& config);
int runBenchmarks();
int runPressureStudy(const std::filesystem::path& path);
int runBenchmarkComparison(int argc, char* argv[]);
