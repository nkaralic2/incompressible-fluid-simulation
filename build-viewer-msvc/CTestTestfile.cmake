# CMake generated Testfile for 
# Source directory: C:/Users/Lenovo/source/repos/incompressible-fluid-simulation
# Build directory: C:/Users/Lenovo/source/repos/incompressible-fluid-simulation/build-viewer-msvc
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test(fluid_sim_correctness "C:/Users/Lenovo/source/repos/incompressible-fluid-simulation/build-viewer-msvc/fluid_sim.exe" "--test")
set_tests_properties(fluid_sim_correctness PROPERTIES  _CMAKE_TEST_BUILD_DEPENDS "C:/Users/Lenovo/source/repos/incompressible-fluid-simulation/build-viewer-msvc/fluid_sim.exe" _BACKTRACE_TRIPLES "C:/Users/Lenovo/source/repos/incompressible-fluid-simulation/CMakeLists.txt;65;add_test;C:/Users/Lenovo/source/repos/incompressible-fluid-simulation/CMakeLists.txt;0;")
