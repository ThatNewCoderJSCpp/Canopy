#ifndef CANOPY_SIGNATURE_HELP_HPP
#define CANOPY_SIGNATURE_HELP_HPP

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace canopy {

struct CallSite {
    bool ok = false;
    std::string callee;
    std::size_t callee_line = 0;
    std::size_t callee_column = 0;
    std::size_t open_line = 0;
    std::size_t open_column = 0;
    char opener = '(';
    std::size_t argument = 0;
    std::size_t arguments = 0;
    std::vector<std::string> named;
};

CallSite find_call_site(const std::string& text, std::size_t line, std::size_t column, const std::string& language);

CallSite find_call_site(const std::string& text, std::size_t line, std::size_t column, const std::string& language, bool angles);

std::vector<std::pair<std::size_t, std::size_t>> signature_parameters(const std::string& signature);

std::vector<std::pair<std::size_t, std::size_t>> signature_parameters(const std::string& signature, bool angle);

std::size_t pick_signature(const std::vector<std::string>& signatures, const CallSite& site);

std::string signature_attribute(const std::vector<std::string>& signatures, const CallSite& site, std::size_t active, const std::string& docs);

} // namespace canopy

#endif // CANOPY_SIGNATURE_HELP_HPP
