#include "BenchmarkRunner.hpp"

#include "BenchmarkPaths.hpp"

#include <chrono>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <spawn.h>
#include <sys/wait.h>

extern char** environ;
#endif

namespace {

#ifdef _WIN32
std::wstring quoteArgument(const std::wstring& arg) {
    std::wstring quoted(1, L'"');
    std::size_t backslashes = 0;
    for (const wchar_t ch : arg) {
        if (ch == L'\\') {
            ++backslashes;
            continue;
        }
        quoted.append(ch == L'"' ? 2 * backslashes + 1 : backslashes, L'\\');
        quoted += ch;
        backslashes = 0;
    }
    quoted.append(2 * backslashes, L'\\');
    quoted += L'"';
    return quoted;
}

int runProcess(const std::filesystem::path& executable,
               const std::vector<std::filesystem::path>& arguments) {
    std::wstring command = quoteArgument(executable.native());
    for (const auto& argument : arguments) {
        command += L' ' + quoteArgument(argument.native());
    }

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, TRUE, 0,
                        nullptr, nullptr, &startup, &process)) {
        return -1;
    }

    CloseHandle(process.hThread);
    DWORD exitCode = 1;
    if (WaitForSingleObject(process.hProcess, INFINITE) == WAIT_OBJECT_0) {
        GetExitCodeProcess(process.hProcess, &exitCode);
    }
    CloseHandle(process.hProcess);
    return static_cast<int>(exitCode);
}
#else
int runProcess(const std::filesystem::path& executable,
               const std::vector<std::filesystem::path>& arguments) {
    std::vector<std::string> storage{executable.native()};
    for (const auto& argument : arguments) {
        storage.push_back(argument.native());
    }
    std::vector<char*> argv;
    for (auto& argument : storage) {
        argv.push_back(argument.data());
    }
    argv.push_back(nullptr);

    pid_t child;
    if (posix_spawnp(&child, argv.front(), nullptr, nullptr, argv.data(), environ) != 0) {
        return -1;
    }
    int status;
    while (waitpid(child, &status, 0) == -1) {
        if (errno != EINTR) return 1;
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}
#endif

} // namespace

int runBenchmarkComparison(int argc, char* argv[]) {
    namespace fs = std::filesystem;
    const fs::path root = benchmarkSourceDirectory;
    const auto script = root / "scripts" / "benchmark-modes.py";
    if (!fs::is_regular_file(script)) {
        std::cerr << "Benchmark script not found at " << script << '\n';
        return 2;
    }

    const auto start = std::chrono::system_clock::now().time_since_epoch().count();
    const auto output = root / "output" / ("compare-" + std::to_string(start));
    std::vector<fs::path> arguments{
        script, "--machine", "local", "--sizes", "128", "--output", output
    };
    for (int i = 0; i < argc; ++i) {
        arguments.emplace_back(argv[i]);
    }

#ifdef _WIN32
    int result = runProcess("py.exe", arguments);
    if (result == -1) {
        result = runProcess("python.exe", arguments);
    }
#else
    const int result = runProcess("python3", arguments);
#endif
    if (result == -1) {
        std::cerr << "Python 3 is required to build and compare the four benchmark modes.\n";
        return 2;
    }
    return result;
}
