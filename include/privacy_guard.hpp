#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <regex>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

struct RedactionReport {
    std::string sanitized_text;
    int redacted_count = 0;
    std::unordered_map<std::string, std::string> token_to_original; // Kept strictly in local RAM
};

class PrivacyGuard {
public:
    explicit PrivacyGuard(std::vector<std::string> custom_terms = {})
        : custom_sensitive_terms_(std::move(custom_terms)) {}

    RedactionReport sanitize(const std::string& input) const {
        RedactionReport report;
        std::string out = input;

        // 1. Custom organization/project keywords
        for (const auto& term : custom_sensitive_terms_) {
            if (term.empty()) continue;
            size_t pos = 0;
            std::string tag = make_tag("TERM", term);
            while ((pos = out.find(term, pos)) != std::string::npos) {
                out.replace(pos, term.size(), tag);
                report.token_to_original[tag] = term;
                report.redacted_count++;
                pos += tag.size();
            }
        }

        // 2. Deterministic regex rules (portable ECMAScript grammar for macOS libc++ & Linux libstdc++)
        static const std::vector<std::pair<std::string, std::regex>> rules = {
            {"JWT",      std::regex(R"(eyJ[A-Za-z0-9_-]{10,}\.eyJ[A-Za-z0-9_-]{10,}\.[A-Za-z0-9_-]{10,})")},
            {"API_KEY",  std::regex(R"(\b(?:sk-[A-Za-z0-9_-]{20,}|AKIA[0-9A-Z]{16}|AIza[0-9A-Za-z_-]{35}|ghp_[A-Za-z0-9]{36})\b)")},
            {"SECRET",   std::regex(R"(\b(?:password|passwd|secret|api_key|token)\s*[:=]\s*[^\s,;\"']{6,})", std::regex::ECMAScript | std::regex::icase)},
            {"EMAIL",    std::regex(R"(\b[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z]{2,}\b)")},
            {"PAN",      std::regex(R"(\b[A-Z]{5}[0-9]{4}[A-Z]\b)")},
            {"SSN",      std::regex(R"(\b\d{3}-\d{2}-\d{4}\b)")},
            {"AADHAAR",  std::regex(R"(\b\d{4}\s\d{4}\s\d{4}\b)")},
            {"PHONE",    std::regex(R"((\+?\d{1,3}[\s-]?)?\b\d{10}\b)")},
            {"IPV4",     std::regex(R"(\b(?:\d{1,3}\.){3}\d{1,3}\b)")}
        };

        for (const auto& rule : rules) {
            out = replace_regex(out, rule.second, rule.first, report);
        }

        // 3. Credit card check (13-19 digits passing Luhn checksum)
        out = redact_luhn_cards(out, report);

        // 4. High-entropy secret detector (catches unknown bearer tokens & keys)
        out = redact_high_entropy_tokens(out, report);

        report.sanitized_text = std::move(out);
        return report;
    }

    static std::string rehydrate(std::string text,
                                 const std::unordered_map<std::string, std::string>& map) {
        for (const auto& kv : map) {
            const auto& tag = kv.first;
            const auto& orig = kv.second;
            size_t pos = 0;
            while ((pos = text.find(tag, pos)) != std::string::npos) {
                text.replace(pos, tag.size(), orig);
                pos += orig.size();
            }
        }
        return text;
    }

private:
    std::vector<std::string> custom_sensitive_terms_;

    static std::string make_tag(const std::string& label, const std::string& val) {
        uint32_t hash = 2166136261u;
        for (unsigned char c : val) {
            hash ^= c;
            hash *= 16777619u;
        }
        std::ostringstream oss;
        oss << "[" << label << "_" << std::hex << std::setw(4) << std::setfill('0') << (hash & 0xFFFFu) << "]";
        return oss.str();
    }

    static std::string replace_regex(const std::string& input, const std::regex& re,
                                     const std::string& label, RedactionReport& report) {
        std::string result;
        auto begin = std::sregex_iterator(input.begin(), input.end(), re);
        auto end = std::sregex_iterator();
        size_t last = 0;
        for (auto it = begin; it != end; ++it) {
            size_t pos = static_cast<size_t>(it->position());
            size_t len = static_cast<size_t>(it->length());
            result.append(input, last, pos - last);
            std::string match = it->str();
            std::string tag = make_tag(label, match);
            result.append(tag);
            report.token_to_original[tag] = match;
            report.redacted_count++;
            last = pos + len;
        }
        result.append(input, last, std::string::npos);
        return result;
    }

    static bool luhn_valid(const std::string& digits) {
        if (digits.size() < 13 || digits.size() > 19) return false;
        int sum = 0;
        bool dbl = false;
        for (int i = static_cast<int>(digits.size()) - 1; i >= 0; --i) {
            int d = digits[i] - '0';
            if (dbl) { d *= 2; if (d > 9) d -= 9; }
            sum += d;
            dbl = !dbl;
        }
        return (sum % 10) == 0;
    }

    static std::string redact_luhn_cards(const std::string& input, RedactionReport& report) {
        static const std::regex card_re(R"(\b(?:\d[ -]?){13,19}\b)");
        std::string result;
        size_t last = 0;
        for (auto it = std::sregex_iterator(input.begin(), input.end(), card_re);
             it != std::sregex_iterator(); ++it) {
            size_t pos = static_cast<size_t>(it->position());
            size_t len = static_cast<size_t>(it->length());
            result.append(input, last, pos - last);
            std::string raw = it->str(), digits;
            for (unsigned char c : raw) {
                if (std::isdigit(c)) digits.push_back(static_cast<char>(c));
            }
            if (luhn_valid(digits)) {
                std::string tag = make_tag("CARD", digits);
                result.append(tag);
                report.token_to_original[tag] = raw;
                report.redacted_count++;
            } else {
                result.append(raw);
            }
            last = pos + len;
        }
        result.append(input, last, std::string::npos);
        return result;
    }

    static double shannon_entropy(const std::string& s) {
        int freq[256] = {0};
        for (unsigned char c : s) freq[c]++;
        double ent = 0.0;
        for (int f : freq) {
            if (f > 0) {
                double p = static_cast<double>(f) / static_cast<double>(s.size());
                ent -= p * std::log2(p);
            }
        }
        return ent;
    }

    static std::string redact_high_entropy_tokens(const std::string& input, RedactionReport& report) {
        static const std::regex tok_re(R"([A-Za-z0-9+/=_-]{24,})");
        std::string result;
        size_t last = 0;
        for (auto it = std::sregex_iterator(input.begin(), input.end(), tok_re);
             it != std::sregex_iterator(); ++it) {
            size_t pos = static_cast<size_t>(it->position());
            size_t len = static_cast<size_t>(it->length());
            result.append(input, last, pos - last);
            std::string tok = it->str();
            bool has_digit = std::any_of(tok.begin(), tok.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
            bool has_alpha = std::any_of(tok.begin(), tok.end(), [](unsigned char c) { return std::isalpha(c) != 0; });
            if (has_digit && has_alpha && shannon_entropy(tok) > 4.25) {
                std::string tag = make_tag("HIGH_ENTROPY", tok);
                result.append(tag);
                report.token_to_original[tag] = tok;
                report.redacted_count++;
            } else {
                result.append(tok);
            }
            last = pos + len;
        }
        result.append(input, last, std::string::npos);
        return result;
    }
};
