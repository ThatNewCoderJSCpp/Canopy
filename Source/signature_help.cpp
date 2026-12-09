#include "canopy/signature_help.hpp"

#include <algorithm>
#include <cctype>

namespace canopy {

namespace {

bool ident_char(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || static_cast<unsigned char>(c) >= 0x80;
}

bool not_a_call(const std::string& word, const std::string& language) {
    static const char* const common[] = { "if", "while", "for", "switch", "catch", "return", "sizeof", "alignof", "decltype", "typeof", "countof", "static_assert", "expects", "requires", "elif", "foreach", "repeat", "match", "until", "noexcept", "defined", "and", "or", "not", "in", "is", "as", "can", "then", "do", "else", "operator", "function", "constructor", "destructor", "template", "throw", "new", "delete" };
    for (const char* k : common) if (word == k) return true;
    if (language == "cpp" || language == "c") {
        static const char* const c_like[] = { "alignas", "co_await", "co_return", "co_yield", "__attribute__" };
        for (const char* k : c_like) if (word == k) return true;
    }
    return false;
}

struct Open {
    char c = '(';
    std::size_t at = 0;
    std::size_t commas = 0;
    bool angle = false;
};

} // namespace

CallSite find_call_site(const std::string& text, std::size_t line, std::size_t column, const std::string& language) {
    return find_call_site(text, line, column, language, true);
}

CallSite find_call_site(const std::string& text, std::size_t line, std::size_t column, const std::string& language, bool template_angles) {
    CallSite site;
    std::size_t caret = 0;
    for (std::size_t l = 0; l < line && caret < text.size(); ++l) {
        const std::size_t nl = text.find('\n', caret);
        if (nl == std::string::npos) return site;
        caret = nl + 1;
    }
    caret = std::min(caret + column, text.size());
    const std::size_t window = 20000;
    std::size_t start = caret > window ? caret - window : 0;
    if (start > 0) {
        const std::size_t nl = text.rfind('\n', start);
        start = nl == std::string::npos ? 0 : nl + 1;
    }
    const bool hash_comments = language == "python" || language == "cmake" || language == "shell";
    const bool angles = template_angles && (language == "walnut" || language == "cpp");
    std::vector<Open> stack;
    std::size_t i = start;
    while (i < caret) {
        const char c = text[i];
        if (!hash_comments && c == '/' && i + 1 < caret && text[i + 1] == '/') {
            const std::size_t nl = text.find('\n', i);
            if (nl == std::string::npos || nl >= caret) return site;
            i = nl + 1;
            continue;
        }
        if (hash_comments && c == '#') {
            const std::size_t nl = text.find('\n', i);
            if (nl == std::string::npos || nl >= caret) return site;
            i = nl + 1;
            continue;
        }
        if (!hash_comments && c == '/' && i + 1 < caret && text[i + 1] == '*') {
            const std::size_t end = text.find("*/", i + 2);
            if (end == std::string::npos || end + 2 > caret) return site;
            i = end + 2;
            continue;
        }
        if (c == '"' || c == '\'' || c == '`') {
            if (c == '\'' && i > 0 && ident_char(text[i - 1]) && language != "python") {
                ++i;
                continue;
            }
            std::size_t j = i + 1;
            bool closed = false;
            while (j < caret) {
                if (text[j] == '\\') {
                    j += 2;
                    continue;
                }
                if (text[j] == '\n' && c != '`') break;
                if (text[j] == c) {
                    closed = true;
                    break;
                }
                ++j;
            }
            if (!closed && j >= caret) return site;
            i = j + 1;
            continue;
        }
        if (c == '<' && angles && i > start && ident_char(text[i - 1]) && !(i + 1 < caret && (text[i + 1] == '<' || text[i + 1] == '='))) {
            stack.push_back(Open{ c, i, 0, true });
        } else if (c == '>' && !stack.empty() && stack.back().angle && !(i > start && (text[i - 1] == '-' || text[i - 1] == '='))) {
            stack.pop_back();
        } else if (c == '(' || c == '[' || c == '{') {
            stack.push_back(Open{ c, i, 0, false });
        } else if (c == ')' || c == ']' || c == '}') {
            const char want = c == ')' ? '(' : c == ']' ? '[' : '{';
            while (!stack.empty() && stack.back().c != want) stack.pop_back();
            if (!stack.empty()) stack.pop_back();
        } else if (c == ';' && language != "walnut") {
            while (!stack.empty() && stack.back().c != '{') stack.pop_back();
        } else if (c == ',' && !stack.empty()) {
            ++stack.back().commas;
        }
        ++i;
    }
    for (std::size_t k = stack.size(); k-- > 0;) {
        const Open& o = stack[k];
        if (o.c == '[') return site;
        std::size_t e = o.at;
        if (o.c == '(') {
            while (e > start && (text[e - 1] == ' ' || text[e - 1] == '\t')) --e;
            if (e > start && text[e - 1] == '>') {
                int depth = 0;
                std::size_t g = e;
                while (g > start) {
                    const char ch = text[g - 1];
                    if (ch == '>') ++depth;
                    else if (ch == '<' && --depth == 0) break;
                    else if (ch == ';' || ch == '{' || ch == '}' || ch == '\n') break;
                    --g;
                }
                if (depth == 0 && g > start) e = g - 1;
            }
        } else if (e == start || !ident_char(text[e - 1])) {
            if (o.c == '{') return site;
            continue;
        }
        if (o.c == '<') {
            std::size_t b = e;
            while (b > start && ident_char(text[b - 1])) --b;
            std::size_t w = b;
            while (w > start && (text[w - 1] == ' ' || text[w - 1] == '\t')) --w;
            std::size_t p = w;
            while (p > start && ident_char(text[p - 1])) --p;
            const std::string before = text.substr(p, w - p);
            if (before == "class" || before == "struct" || before == "union" || before == "function" || before == "concept" || before == "interface") return site;
        }
        std::size_t b = e;
        while (b > start && ident_char(text[b - 1])) --b;
        if (b == e) {
            if (o.c == '{') return site;
            continue;
        }
        const std::string word = text.substr(b, e - b);
        if (std::isdigit(static_cast<unsigned char>(word[0])) || not_a_call(word, language)) return site;
        std::size_t w = b;
        while (w > start && (text[w - 1] == ' ' || text[w - 1] == '\t')) --w;
        std::size_t p = w;
        while (p > start && ident_char(text[p - 1])) --p;
        const std::string previous = text.substr(p, w - p);
        if (previous == "function" || previous == "constructor" || previous == "class" || previous == "struct" || previous == "enum" || previous == "union" || previous == "namespace" || previous == "concept" || previous == "interface") return site;
        site.ok = true;
        site.callee = word;
        site.opener = o.c;
        site.argument = o.commas;
        std::size_t ln = 0;
        std::size_t ls = 0;
        for (std::size_t q = 0; q < b; ++q) {
            if (text[q] == '\n') {
                ++ln;
                ls = q + 1;
            }
        }
        site.callee_line = ln;
        site.callee_column = b - ls;
        std::size_t ol = ln;
        std::size_t os = ls;
        for (std::size_t q = b; q < o.at; ++q) {
            if (text[q] == '\n') {
                ++ol;
                os = q + 1;
            }
        }
        site.open_line = ol;
        site.open_column = o.at - os;
        site.arguments = o.commas + 1;
        std::size_t scan = o.at + 1;
        while (scan < caret && (text[scan] == ' ' || text[scan] == '\t' || text[scan] == '\n' || text[scan] == '\r')) ++scan;
        if (scan >= caret && o.commas == 0) site.arguments = 0;
        return site;
    }
    return site;
}

std::vector<std::pair<std::size_t, std::size_t>> signature_parameters(const std::string& signature) {
    return signature_parameters(signature, false);
}

std::vector<std::pair<std::size_t, std::size_t>> signature_parameters(const std::string& signature, bool angle) {
    std::vector<std::pair<std::size_t, std::size_t>> out;
    std::size_t open = std::string::npos;
    int depth = 0;
    std::size_t name_end = signature.find('(');
    if (angle) {
        const std::size_t lt = signature.find('<');
        if (lt != std::string::npos && lt > 0 && ident_char(signature[lt - 1]) && (name_end == std::string::npos || lt < name_end)) name_end = lt;
        else return out;
    }
    if (!angle && (signature.rfind("template", 0) == 0 || signature.rfind("operator(", 0) == 0)) {
        std::size_t f = signature.find(" function(");
        if (f == std::string::npos) f = signature.find("constructor");
        if (f != std::string::npos) name_end = signature.find('(', f);
    }
    if (name_end == std::string::npos) return out;
    open = name_end;
    std::size_t begin = open + 1;
    for (std::size_t i = open; i < signature.size(); ++i) {
        const char c = signature[i];
        if (c == '"' || c == '\'') {
            const std::size_t close = signature.find(c, i + 1);
            if (close == std::string::npos) break;
            i = close;
            continue;
        }
        if (c == '(' || c == '[' || c == '{' || c == '<') {
            ++depth;
            continue;
        }
        if (c == ')' || c == ']' || c == '}' || c == '>') {
            if (c == '>' && i > 0 && signature[i - 1] == '-') continue;
            --depth;
            if (depth == 0) {
                std::size_t b = begin;
                std::size_t e = i;
                while (b < e && signature[b] == ' ') ++b;
                while (e > b && signature[e - 1] == ' ') --e;
                if (e > b) out.emplace_back(b, e);
                return out;
            }
            continue;
        }
        if (c == ',' && depth == 1) {
            std::size_t b = begin;
            std::size_t e = i;
            while (b < e && signature[b] == ' ') ++b;
            while (e > b && signature[e - 1] == ' ') --e;
            out.emplace_back(b, e);
            begin = i + 1;
        }
    }
    return out;
}

namespace {

bool variadic(const std::string& signature, const std::pair<std::size_t, std::size_t>& p) {
    return signature.substr(p.first, p.second - p.first).find("...") != std::string::npos;
}

std::size_t active_parameter(const std::string& signature, std::size_t argument, bool angle) {
    const auto params = signature_parameters(signature, angle);
    if (params.empty()) return static_cast<std::size_t>(-1);
    if (argument < params.size()) return argument;
    if (variadic(signature, params.back())) return params.size() - 1;
    for (std::size_t i = params.size(); i-- > 0;) if (variadic(signature, params[i])) return i;
    return static_cast<std::size_t>(-1);
}

} // namespace

std::size_t pick_signature(const std::vector<std::string>& signatures, const CallSite& site) {
    std::size_t best = 0;
    long best_score = -1000000;
    for (std::size_t i = 0; i < signatures.size(); ++i) {
        const auto params = signature_parameters(signatures[i], site.opener == '<');
        bool varargs = false;
        std::size_t required = 0;
        for (const auto& p : params) {
            const std::string text = signatures[i].substr(p.first, p.second - p.first);
            if (text.find("...") != std::string::npos) varargs = true;
            else if (text.find('=') == std::string::npos) ++required;
        }
        const std::size_t have = std::max(site.arguments, site.argument + 1);
        long score = 0;
        if (have <= params.size() || varargs) score += 100;
        if (have >= required) score += 20;
        score -= static_cast<long>(params.size() > have ? params.size() - have : 0);
        if (score > best_score) {
            best_score = score;
            best = i;
        }
    }
    return best;
}

std::string signature_attribute(const std::vector<std::string>& signatures, const CallSite& site, std::size_t active, const std::string& docs) {
    if (signatures.empty() || !site.ok) return std::string();
    std::string out = std::to_string(site.open_line + 1) + " " + std::to_string(site.open_column + 1) + " " + std::to_string(std::min(active, signatures.size() - 1)) + "\n";
    for (const std::string& raw : signatures) {
        std::string sig = raw;
        std::replace(sig.begin(), sig.end(), '\n', ' ');
        std::replace(sig.begin(), sig.end(), '\t', ' ');
        const auto params = signature_parameters(sig, site.opener == '<');
        const std::size_t p = active_parameter(sig, site.argument, site.opener == '<');
        std::size_t b = 0;
        std::size_t e = 0;
        if (p < params.size()) {
            b = params[p].first;
            e = params[p].second;
        }
        out += std::to_string(b) + " " + std::to_string(e) + "\t" + sig + "\n";
    }
    if (!docs.empty()) out += "\n" + docs;
    return out;
}

} // namespace canopy
