#pragma once
#include <atomic>
#include <chrono>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>
namespace geo {
namespace fs = std::filesystem;
using Args = std::vector<std::string>;
std::string utf8(const fs::path& p);
fs::path path8(const std::string& s);
struct ProcessResult { int code=-1; std::string output; bool cancelled=false, timedOut=false; };
using LineHandler = std::function<void(const std::string&)>;
ProcessResult runProcess(const Args& args, const std::atomic_bool* cancel=nullptr,
    LineHandler line={}, std::chrono::milliseconds timeout=std::chrono::milliseconds(0));
}
