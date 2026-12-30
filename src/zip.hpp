#pragma once
#include "process.hpp"
namespace geo {
// ZIP64, UTF-8 filenames, store method (already-compressed media).
void exportZip(const fs::path& destination,const std::vector<fs::path>& files,
    const std::atomic_bool* cancel=nullptr,std::function<void(double)> progress={});
}
