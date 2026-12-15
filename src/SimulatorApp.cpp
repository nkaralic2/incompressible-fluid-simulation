#include "SimulatorApp.hpp"

#include "BenchmarkRunner.hpp"
#include "AmdahlProfile.hpp"
#include "SimulatorTests.hpp"

#include <filesystem>
#include <iostream>
#include <string>

int runSimulatorApp(int argc, char* argv[]) {
    if (argc > 1 && std::string(argv[1]) == "--compare") {
        return runBenchmarkComparison(argc - 2, argv + 2);
    }

    SimConfig cfg;
    bool benchmarkMode = false;
    bool testMode = false;
    bool doBenchmarkTiming = false;
    bool referenceMode = false;
    std::string referenceCSV = "benchmarks/reference.csv";
    std::string referenceDetailsCSV;
#ifdef FLUID_AMDAHL_PROFILE
    std::string amdahlCSV;
#endif
    std::string pressureStudyCSV;
    bool nxGiven = false, nyGiven = false;
    std::string versionLabel = "v0-naive";
    int repeats = 5;

    // Parse command-line arguments
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];

        if (arg == "--benchmark") {
            benchmarkMode = true;
        } else if (arg == "--compare") {
            std::cerr << "--compare must be the first argument. Use --compare --help for its options.\n";
            return 2;
        } else if (arg == "--test") {
            testMode = true;
        } else if (arg == "--timed") {
            doBenchmarkTiming = true;
        } else if (arg == "--reference") {
            referenceMode = true;
        } else if (arg == "--reference-csv" && i + 1 < argc) {
            referenceCSV = argv[++i];
#ifdef FLUID_AMDAHL_PROFILE
        } else if (arg == "--amdahl-profile" && i + 1 < argc) {
            amdahlCSV = argv[++i];
#endif
        } else if (arg == "--reference-details" && i + 1 < argc) {
            referenceDetailsCSV = argv[++i];
        } else if (arg == "--pressure-study" && i + 1 < argc) {
            pressureStudyCSV = argv[++i];
        } else if (arg == "--version" && i + 1 < argc) {
            versionLabel = argv[++i];
        } else if (arg == "--repeats" && i + 1 < argc) {
            repeats = std::stoi(argv[++i]);
        } else if (arg == "--no-output") {
            cfg.enableOutput = false;
        } else if (arg == "--nx" && i + 1 < argc) {
            cfg.gridNX = std::stoi(argv[++i]);
            nxGiven = true;
        } else if (arg == "--ny" && i + 1 < argc) {
            cfg.gridNY = std::stoi(argv[++i]);
            nyGiven = true;
        } else if (arg == "--steps" && i + 1 < argc) {
            cfg.numSteps = std::stoi(argv[++i]);
        } else if (arg == "--alpha" && i + 1 < argc) {
            cfg.flipAlpha = std::stof(argv[++i]);
        } else if (arg == "--dt" && i + 1 < argc) {
            cfg.dt = std::stof(argv[++i]);
        } else if (arg == "--pressure-iters" && i + 1 < argc) {
            cfg.pressureIterations = std::stoi(argv[++i]);
        } else if (arg == "--pressure-tolerance" && i + 1 < argc) {
            cfg.pressureTolerance = std::stof(argv[++i]);
        } else if (arg == "--output-interval" && i + 1 < argc) {
            cfg.outputInterval = std::stoi(argv[++i]);
        } else if (arg == "--output-dir" && i + 1 < argc) {
            cfg.outputDir = argv[++i];
        } else if (arg == "--seed" && i + 1 < argc) {
            cfg.seed = static_cast<unsigned int>(std::stoi(argv[++i]));
        } else if (arg == "--help" || arg == "-h") {
            std::cout << "Usage: fluid_sim [OPTIONS]\n"
                      << "\nOptions:\n"
                      << "  --compare [OPTIONS] Build and compare sequential, SIMD, OpenMP and OpenMP + SIMD\n"
                      << "  --benchmark         Run benchmark suite\n"
                      << "  --test              Run correctness tests\n"
                      << "  --timed             Run with per-step timing\n"
                      << "  --reference         Run reference benchmark (grid override with --nx and --ny)\n"
                      << "  --reference-csv FILE Write reference rows to FILE\n"
#ifdef FLUID_AMDAHL_PROFILE
                      << "  --amdahl-profile FILE Write exclusive scalar subphase timings\n"
#endif
                      << "  --reference-details FILE Write repeat times and measure phases in separate runs\n"
                      << "  --pressure-study FILE Write the fixed-input Jacobi study to FILE\n"
                      << "  --version NAME      Label for the reference row (default: v0-naive)\n"
                      << "  --repeats N         Reference benchmark repeats (default: 5)\n"
                      << "  --no-output         Disable file output\n"
                      << "  --nx N              Grid cells in X (default: 128)\n"
                      << "  --ny N              Grid cells in Y (default: 128)\n"
                      << "  --steps N           Number of timesteps (default: 500)\n"
                      << "  --alpha F           PIC/FLIP blend (0=PIC, 1=FLIP, default: 0.95)\n"
                      << "  --dt F              Timestep in seconds (default: 1/60)\n"
                      << "  --pressure-iters N  Jacobi iterations (default: 100)\n"
                      << "  --pressure-tolerance F  Relative pressure convergence tolerance\n"
                      << "  --output-interval N Write every N steps (default: 10)\n"
                      << "  --output-dir DIR    Output directory (default: output)\n"
                      << "  --seed N            Random seed (default: 42)\n"
                      << "  -h, --help          Show this help\n";
            return 0;
        } else {
            std::cerr << "Unknown argument: " << arg << std::endl;
            return 1;
        }
    }

#ifdef FLUID_AMDAHL_PROFILE
    if (!amdahlCSV.empty() && (!referenceMode || !referenceDetailsCSV.empty() || repeats != 1 ||
            std::filesystem::weakly_canonical(std::filesystem::absolute(amdahlCSV)) ==
            std::filesystem::weakly_canonical(std::filesystem::absolute(referenceCSV)))) {
        std::cerr << "Use --amdahl-profile with --reference --repeats 1 and a separate output file.\n";
        return 2;
    }
#endif

    std::string configError;
    if (!cfg.validate(configError)) {
        std::cerr << "Invalid configuration: " << configError << std::endl;
        return 2;
    }

    if (testMode) {
        return runTests();
    }

    if (!pressureStudyCSV.empty()) {
        return runPressureStudy(pressureStudyCSV);
    }

    if (referenceMode) {
        if (!referenceDetailsCSV.empty() &&
            std::filesystem::weakly_canonical(std::filesystem::absolute(referenceDetailsCSV)) ==
            std::filesystem::weakly_canonical(std::filesystem::absolute(referenceCSV))) {
            std::cerr << "Reference summary and details need separate CSV files.\n";
            return 2;
        }
        SimConfig reference = referenceConfig();
        if (nxGiven) reference.gridNX = cfg.gridNX;
        if (nyGiven) reference.gridNY = cfg.gridNY;
        if (!reference.validate(configError)) {
            std::cerr << "Invalid reference configuration: " << configError << std::endl;
            return 2;
        }
#ifdef FLUID_AMDAHL_PROFILE
        amdahl::Profile profile;
        amdahl::Session profiling(amdahlCSV.empty() ? nullptr : &profile);
#endif
        ReferenceResult result = runReferenceBenchmark(versionLabel, repeats, reference);
#ifdef FLUID_AMDAHL_PROFILE
        if (!amdahlCSV.empty() && !profile.write(amdahlCSV)) {
            std::cerr << "Could not write Amdahl profile.\n";
            return 3;
        }
#endif
        printReferenceResult(result);
        if (result.controlStable && !referenceDetailsCSV.empty()) {
            const auto phases = runReferenceBenchmark(versionLabel, repeats, reference, true);
            if (!writeReferenceDetails(result, phases, referenceDetailsCSV)) return 3;
        }
        appendReferenceCSV(result, referenceCSV);
        return result.controlStable ? 0 : 3;
    }

    if (benchmarkMode) {
        return runBenchmarks();
    }

    // Default or timed simulation
    if (doBenchmarkTiming) {
        Benchmark bench = runBenchmarked(cfg);
        bench.printSummary();
        bench.exportCSV("benchmarks/bench_custom.csv");
        bench.exportSummaryCSV("benchmarks/benchmark_summary.csv");
    } else {
        FLIPSimulator sim(cfg);
        sim.initialize();
        sim.run();

        std::cout << "\nSimulation complete. " << sim.particles.size() << " particles, "
                  << cfg.numSteps << " steps." << std::endl;
    }

    return 0;
}
