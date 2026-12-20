#include <cassert>
#include <exception>
#include <iostream>
#include <string>

#include "privacy_guard.hpp"

static void test_pii_and_secrets_redaction() {
    PrivacyGuard guard({"ProjectApollo"});
    std::string raw =
        "Owner ananya@corp.com | PAN ABCDE1234F | SSN 123-45-6789 | "
        "Key sk-1234567890abcdefghijklmnop | ProjectApollo | IP 10.20.30.40";

    auto rep = guard.sanitize(raw);
    assert(rep.redacted_count >= 6);
    assert(rep.sanitized_text.find("ananya@corp.com") == std::string::npos);
    assert(rep.sanitized_text.find("ABCDE1234F") == std::string::npos);
    assert(rep.sanitized_text.find("123-45-6789") == std::string::npos);
    assert(rep.sanitized_text.find("ProjectApollo") == std::string::npos);
    assert(rep.sanitized_text.find("10.20.30.40") == std::string::npos);
    assert(PrivacyGuard::rehydrate(rep.sanitized_text, rep.token_to_original) == raw);
    std::cout << "[PASS] test_pii_and_secrets_redaction (" << rep.redacted_count
              << " redactions + round-trip rehydration)\n";
}

static void test_deterministic_entity_tagging() {
    PrivacyGuard guard;
    std::string raw = "From alice@example.com to bob@example.com, cc alice@example.com";
    auto rep = guard.sanitize(raw);
    assert(rep.redacted_count == 3);
    assert(rep.token_to_original.size() == 2); // Same email maps to identical deterministic tag
    assert(PrivacyGuard::rehydrate(rep.sanitized_text, rep.token_to_original) == raw);
    std::cout << "[PASS] test_deterministic_entity_tagging (consistent FNV-1a tags verified)\n";
}

static void test_luhn_and_entropy_detection() {
    PrivacyGuard guard;
    // Valid Luhn test card (4111-1111-1111-1111) + high-entropy opaque bearer token
    std::string raw = "Card 4111-1111-1111-1111 and token Z9xK2mQ8pL4vR7nW1cB5tY0jH6fD3sA9";
    auto rep = guard.sanitize(raw);
    assert(rep.redacted_count >= 2);
    assert(rep.sanitized_text.find("4111-1111-1111-1111") == std::string::npos);
    assert(rep.sanitized_text.find("Z9xK2mQ8pL4vR7nW1cB5tY0jH6fD3sA9") == std::string::npos);
    assert(PrivacyGuard::rehydrate(rep.sanitized_text, rep.token_to_original) == raw);
    std::cout << "[PASS] test_luhn_and_entropy_detection (Luhn card + Shannon entropy secret masked)\n";
}

int main() {
    try {
        test_pii_and_secrets_redaction();
        test_deterministic_entity_tagging();
        test_luhn_and_entropy_detection();
        std::cout << "ALL VAULTMCP CORE TESTS PASSED.\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "[FAIL] Uncaught exception: " << e.what() << "\n";
        return 1;
    }
}
