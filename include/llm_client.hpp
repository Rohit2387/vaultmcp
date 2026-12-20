#pragma once
#include <httplib.h>
#include <nlohmann/json.hpp>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "privacy_guard.hpp"

using json = nlohmann::json;

struct AppConfig {
    std::string mode = "local"; // "local" (default) or "cloud"
    std::string local_url = "http://127.0.0.1:11434";
    std::string local_model = "qwen2.5:7b";
    std::string embed_model = "nomic-embed-text";

    // Optional cloud settings (never used unless mode == "cloud" or --cloud flag passed)
    std::string cloud_url = "https://api.openai.com";
    std::string cloud_path = "/v1/chat/completions";
    std::string cloud_model = "gpt-4o-mini";
    std::string cloud_api_key_env = "VAULTMCP_CLOUD_KEY";
    bool rehydrate_locally = true;
    std::vector<std::string> custom_redactions;

    static std::string default_config_path() {
        const char* home = std::getenv("HOME");
#ifdef _WIN32
        if (!home) home = std::getenv("USERPROFILE");
#endif
        std::filesystem::path dir = std::filesystem::path(home ? home : ".") / ".vaultmcp";
        std::filesystem::create_directories(dir);
        return (dir / "config.json").string();
    }

    static AppConfig load() {
        AppConfig cfg;
        std::ifstream f(default_config_path());
        if (!f) return cfg;
        try {
            json j = json::parse(f);
            cfg.mode = j.value("mode", cfg.mode);
            cfg.local_url = j.value("local_url", cfg.local_url);
            cfg.local_model = j.value("local_model", cfg.local_model);
            cfg.embed_model = j.value("embed_model", cfg.embed_model);
            cfg.cloud_url = j.value("cloud_url", cfg.cloud_url);
            cfg.cloud_path = j.value("cloud_path", cfg.cloud_path);
            cfg.cloud_model = j.value("cloud_model", cfg.cloud_model);
            cfg.cloud_api_key_env = j.value("cloud_api_key_env", cfg.cloud_api_key_env);
            cfg.rehydrate_locally = j.value("rehydrate_locally", cfg.rehydrate_locally);
            if (j.contains("custom_redactions"))
                cfg.custom_redactions = j["custom_redactions"].get<std::vector<std::string>>();
        } catch (...) {}
        return cfg;
    }

    json to_json() const {
        return json{
            {"mode", mode}, {"local_url", local_url}, {"local_model", local_model},
            {"embed_model", embed_model}, {"cloud_url", cloud_url}, {"cloud_path", cloud_path},
            {"cloud_model", cloud_model}, {"cloud_api_key_env", cloud_api_key_env},
            {"rehydrate_locally", rehydrate_locally}, {"custom_redactions", custom_redactions}
        };
    }

    void save() const {
        std::ofstream f(default_config_path());
        f << to_json().dump(2) << "\n";
    }
};

struct ChatResult {
    std::string reply;
    int redacted_count = 0;
    bool used_cloud = false;
    bool dry_run = false;
    std::string model_used;
};

class LlmClient {
public:
    explicit LlmClient(AppConfig cfg) : cfg_(std::move(cfg)) {}

    void set_config(AppConfig cfg) { cfg_ = std::move(cfg); }
    const AppConfig& config() const { return cfg_; }

    bool check_ollama_health(std::vector<std::string>& models_out) const {
        models_out.clear();
        httplib::Client cli(cfg_.local_url);
        cli.set_connection_timeout(2);
        cli.set_read_timeout(4);
        auto res = cli.Get("/api/tags");
        if (!res || res->status != 200) return false;
        try {
            auto j = json::parse(res->body);
            if (j.contains("models") && j["models"].is_array()) {
                for (const auto& m : j["models"]) {
                    if (m.contains("name") && m["name"].is_string()) {
                        models_out.push_back(m["name"].get<std::string>());
                    }
                }
            }
        } catch (...) {}
        return true;
    }

    std::vector<float> embed_local(const std::string& text) const {
        httplib::Client cli(cfg_.local_url);
        cli.set_connection_timeout(2);
        cli.set_read_timeout(15);
        json req = {{"model", cfg_.embed_model}, {"prompt", text}};
        auto res = cli.Post("/api/embeddings", req.dump(), "application/json");
        if (!res || res->status != 200) return {};
        try {
            auto j = json::parse(res->body);
            if (j.contains("embedding")) return j["embedding"].get<std::vector<float>>();
        } catch (...) {}
        return {};
    }

    ChatResult chat_detailed(const std::string& system_prompt, const std::string& user_prompt,
                             bool use_cloud, bool dry_run = false) const {
        ChatResult out;
        out.used_cloud = use_cloud;
        out.dry_run = dry_run;

        if (!use_cloud) {
            out.model_used = cfg_.local_model;
            out.reply = chat_ollama_local(system_prompt, user_prompt);
            return out;
        }

        // MANDATORY PRIVACY GATE BEFORE CLOUD EGRESS
        out.model_used = cfg_.cloud_model;
        PrivacyGuard guard(cfg_.custom_redactions);
        auto safe_sys = guard.sanitize(system_prompt);
        auto safe_usr = guard.sanitize(user_prompt);
        out.redacted_count = safe_sys.redacted_count + safe_usr.redacted_count;

        std::cerr << "[PrivacyGuard] Cloud mode active. Redacted " << out.redacted_count
                  << " sensitive item(s) before leaving localhost.\n";

        if (dry_run) {
            out.reply = safe_usr.sanitized_text;
            return out;
        }

        std::string reply = chat_cloud_openai_compat(safe_sys.sanitized_text, safe_usr.sanitized_text);

        if (cfg_.rehydrate_locally) {
            reply = PrivacyGuard::rehydrate(reply, safe_usr.token_to_original);
            reply = PrivacyGuard::rehydrate(reply, safe_sys.token_to_original);
        }
        out.reply = std::move(reply);
        return out;
    }

    std::string chat(const std::string& system_prompt, const std::string& user_prompt,
                     bool use_cloud, bool dry_run = false) const {
        auto r = chat_detailed(system_prompt, user_prompt, use_cloud, dry_run);
        if (r.dry_run) return "[DRY-RUN CLOUD PAYLOAD]\n" + r.reply;
        return r.reply;
    }

    static void run_interactive_setup() {
        AppConfig cfg = AppConfig::load();
        std::cout << "=== VaultMCP Edge AI Setup Wizard ===\n\n";

        httplib::Client cli(cfg.local_url);
        cli.set_connection_timeout(2);
        bool ollama_up = static_cast<bool>(cli.Get("/api/tags"));

        if (!ollama_up) {
            std::cout << "Local Ollama runtime not detected at " << cfg.local_url << ".\n"
                      << "Install & start Ollama automatically now? [Y/n]: ";
            std::string ans;
            std::getline(std::cin, ans);
            if (ans.empty() || ans[0] == 'y' || ans[0] == 'Y') {
#ifdef __APPLE__
                std::system("brew install ollama || curl -fsSL https://ollama.com/install.sh | sh");
                std::system("brew services start ollama >/dev/null 2>&1 || (ollama serve >/dev/null 2>&1 &)");
                std::system("sleep 2");
#elif _WIN32
                std::system("winget install --id Ollama.Ollama -e --accept-source-agreements");
#else
                std::system("curl -fsSL https://ollama.com/install.sh | sh");
                std::system("ollama serve >/dev/null 2>&1 &");
                std::system("sleep 2");
#endif
            }
        } else {
            std::cout << "[OK] Local Ollama runtime detected.\n";
        }

        std::cout << "\nSelect default LOCAL model (runs 100% offline on edge):\n"
                  << "  1) llama3.2:3b      (Fast, ~2 GB RAM)\n"
                  << "  2) qwen2.5:7b       (Balanced RAG & SQL, ~5 GB RAM) [Default]\n"
                  << "  3) gemma3:12b       (High accuracy, ~8 GB RAM)\n"
                  << "Choice [1-3]: ";
        std::string choice;
        std::getline(std::cin, choice);
        if (choice == "1") cfg.local_model = "llama3.2:3b";
        else if (choice == "3") cfg.local_model = "gemma3:12b";
        else cfg.local_model = "qwen2.5:7b";

        cfg.mode = "local";
        cfg.save();

        std::cout << "\nPulling local chat model (" << cfg.local_model << ") and embedding model ("
                  << cfg.embed_model << ")...\n";
        std::system(("ollama pull " + cfg.local_model).c_str());
        std::system(("ollama pull " + cfg.embed_model).c_str());

        std::cout << "\n[Done] Config saved to " << AppConfig::default_config_path() << "\n"
                  << "Launch the local web UI anytime with: vaultmcp ui\n";
    }

private:
    AppConfig cfg_;

    std::string chat_ollama_local(const std::string& sys, const std::string& usr) const {
        httplib::Client cli(cfg_.local_url);
        cli.set_connection_timeout(3);
        cli.set_read_timeout(180);
        json req = {
            {"model", cfg_.local_model},
            {"stream", false},
            {"messages", {
                {{"role", "system"}, {"content", sys}},
                {{"role", "user"}, {"content", usr}}
            }}
        };
        auto res = cli.Post("/api/chat", req.dump(), "application/json");
        if (!res) {
            return "Local LLM error: could not connect to Ollama at " + cfg_.local_url +
                   ". Ensure Ollama is running (`ollama serve`).";
        }
        if (res->status != 200) {
            return "Local LLM error (HTTP " + std::to_string(res->status) + "): " + res->body;
        }
        try {
            return json::parse(res->body)["message"]["content"].get<std::string>();
        } catch (const std::exception& e) {
            return std::string("Local LLM parse error: ") + e.what();
        }
    }

    std::string chat_cloud_openai_compat(const std::string& sys, const std::string& usr) const {
        const char* key = std::getenv(cfg_.cloud_api_key_env.c_str());
        if (!key) {
            return "Cloud API key missing. Set env var: " + cfg_.cloud_api_key_env;
        }
        httplib::Client cli(cfg_.cloud_url);
        cli.set_connection_timeout(5);
        cli.set_read_timeout(90);
        httplib::Headers hdrs = {{"Authorization", std::string("Bearer ") + key}};
        json req = {
            {"model", cfg_.cloud_model},
            {"messages", {
                {{"role", "system"}, {"content", sys}},
                {{"role", "user"}, {"content", usr}}
            }}
        };
        auto res = cli.Post(cfg_.cloud_path, hdrs, req.dump(), "application/json");
        if (!res) {
            return "Cloud request failed: network/TLS error. Ensure binary was built with OpenSSL.";
        }
        if (res->status != 200) {
            return "Cloud request failed (HTTP " + std::to_string(res->status) + "): " + res->body;
        }
        try {
            return json::parse(res->body)["choices"][0]["message"]["content"].get<std::string>();
        } catch (const std::exception& e) {
            return std::string("Cloud response parse error: ") + e.what();
        }
    }
};
