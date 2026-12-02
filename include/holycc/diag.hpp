#pragma once

#include <cstdint>
#include <ostream>
#include <string>
#include <vector>

namespace holycc {

struct SourceLoc {
    std::uint32_t line = 1;
    std::uint32_t column = 1;
};

struct Diagnostic {
    SourceLoc loc;
    std::string message;
};

class Diagnostics {
public:
    void error(SourceLoc loc, std::string message);
    [[nodiscard]] bool has_errors() const { return !errors_.empty(); }
    [[nodiscard]] const std::vector<Diagnostic>& errors() const { return errors_; }
    void print(const std::string& filename, std::ostream& out) const;

private:
    std::vector<Diagnostic> errors_;
};

} // namespace holycc
