#pragma once
#include <chrono>
#include <filesystem>
struct TempDir {
    const std::filesystem::path path = std::filesystem::temp_directory_path() /
        ("opensam-stability-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    TempDir() { std::filesystem::create_directory(path); }
    ~TempDir() { std::filesystem::remove_all(path); }
};
