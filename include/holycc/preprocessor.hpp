#pragma once

#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

#include "holycc/diag.hpp"

namespace holycc {

// A small HolyC preprocessor: object-like #define/#undef, conditional
// compilation and #include. Line count is preserved for diagnostics.
class Preprocessor {
public:
    Preprocessor(Diagnostics& diagnostics, const std::filesystem::path& root);

    [[nodiscard]] std::string process(const std::string& source,
                                      const std::filesystem::path& path);

private:
    struct Conditional {
        bool parent = true;
        bool taken = false;
        bool active = true;
    };

    [[nodiscard]] std::string expand(const std::string& line, int depth) const;
    [[nodiscard]] static std::string trim(const std::string& text);

    Diagnostics& diagnostics_;
    std::filesystem::path root_;
    std::unordered_map<std::string, std::string> macros_;
    std::vector<Conditional> conditionals_;
    int include_depth_ = 0;
};

} // namespace holycc
