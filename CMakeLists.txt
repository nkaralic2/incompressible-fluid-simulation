cmake_minimum_required(VERSION 3.16)
project(FluidSimulation LANGUAGES CXX)

enable_testing()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

configure_file(include/BenchmarkPaths.hpp.in BenchmarkPaths.hpp @ONLY)
# ---------------------------------------------------------------------------
# Build options
# Sve optimizacijske opcije su ISKLJUCENE po zadanom, da svi clanovi tima
# po zadanom grade isti (naivni, sekvencijalni) build.
# ---------------------------------------------------------------------------
option(USE_OPENMP "Link OpenMP (paralelne verzije, v1+)" OFF)
option(USE_NATIVE "Compile for the local CPU (-O3 -march=native, stable FP controls); rezultati nisu prenosivi izmedju racunara" OFF)
option(USE_GPROF  "Add -pg for gprof (rezerva ako AMD uProf ne radi)" OFF)
option(BUILD_SFML_VIEWER "Build the real-time SFML visualization" ON)

# Explicit, comparable benchmark builds. Empty preserves the regular build options.
set(FLUID_BENCHMARK_MODE "" CACHE STRING "Benchmark build: sequential, simd, openmp, or openmp-simd")
set_property(CACHE FLUID_BENCHMARK_MODE PROPERTY STRINGS "" sequential simd openmp openmp-simd)
if(FLUID_BENCHMARK_MODE)
    if(NOT FLUID_BENCHMARK_MODE MATCHES "^(sequential|simd|openmp|openmp-simd)$")
        message(FATAL_ERROR "Invalid FLUID_BENCHMARK_MODE: ${FLUID_BENCHMARK_MODE}")
    endif()
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang)$" OR MSVC)
        message(FATAL_ERROR "Benchmark modes require GCC or Clang with the GNU command-line frontend.")
    endif()
    set(USE_NATIVE ON)
    set(USE_GPROF OFF)
    set(USE_OPENMP OFF)
    if(FLUID_BENCHMARK_MODE MATCHES "^openmp")
        set(USE_OPENMP ON)
    endif()
endif()

# ---------------------------------------------------------------------------
# Zadani build: RelWithDebInfo (-O2 + debug simboli, za profiliranje)
# ---------------------------------------------------------------------------
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

# Compiler flags
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    set(CMAKE_CXX_FLAGS_RELEASE "-O2 -DNDEBUG")
    # -fno-omit-frame-pointer: profiler moze pouzdano rekonstruisati call stack
    set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "-O2 -g -DNDEBUG -fno-omit-frame-pointer")
    set(CMAKE_CXX_FLAGS_DEBUG "-g -O0 -Wall -Wextra -Wpedantic")
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    set(CMAKE_CXX_FLAGS_RELEASE "/O2 /DNDEBUG")
    set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "/O2 /Zi /DNDEBUG")
    set(CMAKE_CXX_FLAGS_DEBUG "/Zi /Od /W4")
endif()

if(USE_NATIVE AND NOT (CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_ID STREQUAL "Clang"))
    message(WARNING "USE_NATIVE is only supported for GCC/Clang and will be ignored")
endif()

# Include directory
include_directories(${CMAKE_SOURCE_DIR}/include)

# Source files for the main simulator library
set(SIM_CORE_SOURCES
    src/Grid.cpp
    src/FLIPSimulator.cpp
    src/PressureSolver.cpp
)

set(SIM_SOURCES
    ${SIM_CORE_SOURCES}
    src/Benchmark.cpp
)

# Main executable
add_executable(fluid_sim
    src/main.cpp
    src/SimulatorApp.cpp
    src/BenchmarkRunner.cpp
    src/BenchmarkComparison.cpp
    tests/SimulatorTests.cpp
    ${SIM_SOURCES}
)
target_include_directories(fluid_sim PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
set(SIM_TARGETS fluid_sim)

option(FLUID_AMDAHL_PROFILE "Collect exclusive scalar timings for the Amdahl experiment" OFF)
if(FLUID_AMDAHL_PROFILE)
    if(NOT FLUID_BENCHMARK_MODE STREQUAL "sequential")
        message(FATAL_ERROR "FLUID_AMDAHL_PROFILE requires FLUID_BENCHMARK_MODE=sequential")
    endif()
    target_compile_definitions(fluid_sim PRIVATE FLUID_AMDAHL_PROFILE)
endif()

add_test(NAME fluid_sim_correctness COMMAND fluid_sim --test)

if(BUILD_SFML_VIEWER)
    find_package(SFML 3 COMPONENTS Graphics Window System CONFIG QUIET)
    if(SFML_FOUND)
        add_executable(fluid_viewer
            src/SFMLViewer.cpp
            ${SIM_CORE_SOURCES}
        )
        target_compile_definitions(fluid_viewer PRIVATE
            WATER_SHADER_PATH="${CMAKE_SOURCE_DIR}/shaders/water.frag"
        )
        target_link_libraries(fluid_viewer PRIVATE SFML::Graphics SFML::Window SFML::System)
        list(APPEND SIM_TARGETS fluid_viewer)
        message(STATUS "SFML viewer: enabled")
    else()
        message(WARNING "SFML not found: fluid_viewer will not be built")
    endif()
endif()

# ---------------------------------------------------------------------------
# Optional switches applied to every executable
# ---------------------------------------------------------------------------
if(USE_OPENMP)
    find_package(OpenMP REQUIRED)
endif()

foreach(sim_target ${SIM_TARGETS})
    if(USE_OPENMP)
        target_link_libraries(${sim_target} PRIVATE OpenMP::OpenMP_CXX)
        target_compile_definitions(${sim_target} PRIVATE USE_OPENMP)
    endif()
    if(USE_NATIVE AND (CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_ID STREQUAL "Clang"))
        target_compile_options(${sim_target} PRIVATE -O3 -march=native -ffp-contract=off)
    endif()
    if(FLUID_BENCHMARK_MODE STREQUAL "simd")
        target_compile_options(${sim_target} PRIVATE
            -fopenmp-simd
            -mavx2
            -fno-tree-loop-vectorize
            -fno-tree-slp-vectorize
        )
    elseif(FLUID_BENCHMARK_MODE STREQUAL "openmp-simd")
        target_compile_options(${sim_target} PRIVATE
            -fopenmp-simd
            -mavx2
            -fno-tree-loop-vectorize
            -fno-tree-slp-vectorize
        )
    elseif(FLUID_BENCHMARK_MODE MATCHES "^(sequential|openmp)$")
        target_compile_definitions(${sim_target} PRIVATE FLUID_DISABLE_SIMD)
        if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
            target_compile_options(${sim_target} PRIVATE -fno-tree-loop-vectorize -fno-tree-slp-vectorize)
        else()
            target_compile_options(${sim_target} PRIVATE -fno-vectorize -fno-slp-vectorize)
        endif()
    endif()
    if(USE_GPROF)
        target_compile_options(${sim_target} PRIVATE -pg)
        target_link_options(${sim_target} PRIVATE -pg)
    endif()
endforeach()

# Create output directories
file(MAKE_DIRECTORY ${CMAKE_SOURCE_DIR}/output)
file(MAKE_DIRECTORY ${CMAKE_SOURCE_DIR}/benchmarks)

# Print configuration
message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "C++ compiler: ${CMAKE_CXX_COMPILER}")
message(STATUS "C++ standard: C++${CMAKE_CXX_STANDARD}")
message(STATUS "USE_OPENMP: ${USE_OPENMP}")
message(STATUS "USE_NATIVE: ${USE_NATIVE}")
message(STATUS "USE_GPROF:  ${USE_GPROF}")
