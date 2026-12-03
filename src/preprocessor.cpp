#include "holycc/preprocessor.hpp"

#include <cctype>
#include <fstream>
#include <iterator>
#include <sstream>

namespace holycc {
namespace {

bool is_ident_start(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

bool is_ident_char(char c) {
    return is_ident_start(c) || (c >= '0' && c <= '9');
}

} // namespace

Preprocessor::Preprocessor(Diagnostics& diagnostics, const std::filesystem::path& root)
    : diagnostics_(diagnostics), root_(root) {}

std::string Preprocessor::trim(const std::string& text) {
    const std::size_t begin = text.find_first_not_of(" \t\r");
    if (begin == std::string::npos) {
        return {};
    }
    const std::size_t end = text.find_last_not_of(" \t\r");
    return text.substr(begin, end - begin + 1);
}

std::string Preprocessor::expand(const std::string& line, int depth) const {
    if (depth > 16) {
        return line;
    }
    std::string result;
    std::size_t i = 0;
    while (i < line.size()) {
        const char c = line[i];
        if (c == '"' || c == '\'') {
            const char quote = c;
            result.push_back(c);
            ++i;
            while (i < line.size()) {
                const char current = line[i];
                result.push_back(current);
                ++i;
                if (current == '\\' && i < line.size()) {
                    result.push_back(line[i]);
                    ++i;
                    continue;
                }
                if (current == quote) {
                    break;
                }
            }
            continue;
        }
        if (c == '/' && i + 1 < line.size() && line[i + 1] == '/') {
            result.append(line.substr(i));
            break;
        }
        if (is_ident_start(c)) {
            std::size_t end = i + 1;
            while (end < line.size() && is_ident_char(line[end])) {
                ++end;
            }
            const std::string name = line.substr(i, end - i);
            const auto found = macros_.find(name);
            if (found != macros_.end()) {
                result += expand(found->second, depth + 1);
            } else {
                result += name;
            }
            i = end;
            continue;
        }
        result.push_back(c);
        ++i;
    }
    return result;
}

std::string Preprocessor::process(const std::string& source,
                                  const std::filesystem::path& path) {
    std::string output;
    std::istringstream lines(source);
    std::string line;
    std::uint32_t line_number = 0;

    auto active = [&]() {
        for (const Conditional& frame : conditionals_) {
            if (!frame.active) {
                return false;
            }
        }
        return true;
    };

    while (std::getline(lines, line)) {
        ++line_number;
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        const std::string stripped = trim(line);
        if (!stripped.empty() && stripped.front() == '#') {
            std::istringstream directive(stripped.substr(1));
            std::string name;
            directive >> name;

            if (name == "define") {
                std::string macro;
                directive >> macro;
                std::string value;
                std::getline(directive, value);
                if (active() && !macro.empty()) {
                    macros_[macro] = trim(value);
                }
                output.push_back('\n');
                continue;
            }
            if (name == "undef") {
                std::string macro;
                directive >> macro;
                if (active()) {
                    macros_.erase(macro);
                }
                output.push_back('\n');
                continue;
            }
            if (name == "ifdef" || name == "ifndef") {
                std::string macro;
                directive >> macro;
                const bool defined = macros_.count(macro) != 0;
                const bool parent = active();
                const bool condition = name == "ifdef" ? defined : !defined;
                Conditional frame;
                frame.parent = parent;
                frame.active = parent && condition;
                frame.taken = frame.active;
                conditionals_.push_back(frame);
                output.push_back('\n');
                continue;
            }
            if (name == "elifdef") {
                std::string macro;
                directive >> macro;
                if (!conditionals_.empty()) {
                    Conditional& frame = conditionals_.back();
                    const bool condition = macros_.count(macro) != 0;
                    frame.active = frame.parent && !frame.taken && condition;
                    frame.taken = frame.taken || frame.active;
                }
                output.push_back('\n');
                continue;
            }
            if (name == "else") {
                if (!conditionals_.empty()) {
                    Conditional& frame = conditionals_.back();
                    frame.active = frame.parent && !frame.taken;
                    frame.taken = true;
                }
                output.push_back('\n');
                continue;
            }
            if (name == "endif") {
                if (!conditionals_.empty()) {
                    conditionals_.pop_back();
                }
                output.push_back('\n');
                continue;
            }
            if (name == "error") {
                if (active()) {
                    std::string message;
                    std::getline(directive, message);
                    diagnostics_.error(SourceLoc{line_number, 1}, trim(message));
                }
                output.push_back('\n');
                continue;
            }
            if (name == "include") {
                if (active() && include_depth_ < 32) {
                    std::string target;
                    std::getline(directive, target);
                    target = trim(target);
                    if (target.size() >= 2 && target.front() == '"' &&
                        target.back() == '"') {
                        target = target.substr(1, target.size() - 2);
                    }
                    std::filesystem::path include_path(target);
                    if (include_path.is_relative()) {
                        include_path = path.parent_path() / include_path;
                    }
                    std::ifstream stream(include_path, std::ios::binary);
                    if (!stream) {
                        diagnostics_.error(SourceLoc{line_number, 1},
                                           "cannot open include '" + target + "'");
                    } else {
                        const std::string included(
                            (std::istreambuf_iterator<char>(stream)),
                            std::istreambuf_iterator<char>());
                        ++include_depth_;
                        output += process(included, include_path);
                        --include_depth_;
                    }
                }
                output.push_back('\n');
                continue;
            }

            // Unknown directive: leave it alone for the lexer to report.
            output.push_back('\n');
            continue;
        }

        if (active()) {
            output += expand(line, 0);
        }
        output.push_back('\n');
    }

    return output;
}

} // namespace holycc
