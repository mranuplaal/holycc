#include "holycc/diag.hpp"

#include <utility>

namespace holycc {

void Diagnostics::error(SourceLoc loc, std::string message) {
    errors_.push_back(Diagnostic{loc, std::move(message)});
}

void Diagnostics::print(const std::string& filename, std::ostream& out) const {
    for (const Diagnostic& diagnostic : errors_) {
        out << filename << ':' << diagnostic.loc.line << ':' << diagnostic.loc.column
            << ": error: " << diagnostic.message << '\n';
    }
}

} // namespace holycc
