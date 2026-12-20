#include <filesystem>
#include <iostream>
#include <nlohmann/json.hpp>
#include <sstream>
#include <string>
#include <vector>

#include "extractors.hpp"
#include "llm_client.hpp"
#include "privacy_guard.hpp"
#include "rag_store.hpp"
#include "web_ui.hpp"

using json = nlohmann::json;
namespace fs = std::filesystem;

static std::string vault_db_path() {
    const char* home = std::getenv("HOME");
#ifdef _WIN32
    if (!home) home = std::getenv("USERPROFILE");
#endif
    fs::path dir = fs::path(home ? home : ".") / ".vaultmcp";
    fs::create_directories(dir);
    return (dir / "vault.db").string();
}

static void ingest_path(const fs::path& target, bool local_only, RagStore& store, const LlmClient& llm) {
    auto process_one = [&](const fs::path& file) {
        try {
            std::string text = Extractors::extract_file(file);
            auto chunks = RagStore::chunk_text(text);
            store.delete_source(file.string());
            for (const auto& ch : chunks) {
                auto emb = llm.embed_local(ch);
                store.add_chunk(file.string(), ch, local_only, emb);
            }
            std::cout << "[Indexed] " << file.string() << " (" << chunks.size() << " chunks"
                      << (local_only ? ", STRICT-LOCAL" : "") << ")\n";
        } catch (const std::exception& e) {
            std::cerr << "[Skipped] " << file.string() << ": " << e.what() << "\n";
        }
    };

    if (fs::is_directory(target)) {
        for (const auto& entry : fs::recursive_directory_iterator(target)) {
            if (entry.is_regular_file()) process_one(entry.path());
        }
    } else {
        process_one(target);
    }
}

static std::string run_rag_qa(const std::string& question, bool use_cloud, bool dry_run,
                              RagStore& store, const LlmClient& llm) {
    auto q_emb = llm.embed_local(question);
    auto hits = store.search(question, 5, /*allow_local_only=*/!use_cloud, q_emb);

    std::ostringstream ctx;
    for (const auto& h : hits) {
        ctx << "Source: " << h.source << "\n" << h.content << "\n---\n";
    }
    if (hits.empty()) ctx << "(No matching local documents found.)\n";

    std::string sys = "Answer concisely using ONLY the provided context. Cite the Source filename.";
    std::string usr = "Context:\n" + ctx.str() + "\nQuestion: " + question;
    return llm.chat(sys, usr, use_cloud, dry_run);
}

static void run_mcp_server(RagStore& store, const LlmClient& llm, const AppConfig& cfg) {
    std::string line;
    while (std::getline(std::cin, line)) {
        if (line.empty()) continue;
        json req;
        try { req = json::parse(line); } catch (...) { continue; }

        if (!req.contains("id")) continue;
        json id = req["id"];
        std::string method = req.value("method", "");
        json resp = {{"jsonrpc", "2.0"}, {"id", id}};

        if (method == "initialize") {
            resp["result"] = {
                {"protocolVersion", "2024-11-05"},
                {"capabilities", {{"tools", json::object()}}},
                {"serverInfo", {{"name", "vaultmcp"}, {"version", "2.0.0"}}}
            };
        } else if (method == "tools/list") {
            resp["result"] = {
                {"tools", {
                    {
                        {"name", "search_knowledge"},
                        {"description", "Search locally indexed PDF, DOCX, XLSX, CSV, JSON, and DB summaries."},
                        {"inputSchema", {
                            {"type", "object"},
                            {"properties", {
                                {"query", {{"type", "string"}}},
                                {"top_k", {{"type", "integer"}, {"default", 5}}},
                                {"sanitize_for_cloud", {{"type", "boolean"}, {"default", true}}}
                            }},
                            {"required", {"query"}}
                        }}
                    },
                    {
                        {"name", "ask_vault"},
                        {"description", "Run RAG Q&A using the default local AI model (or privacy-filtered cloud model)."},
                        {"inputSchema", {
                            {"type", "object"},
                            {"properties", {
                                {"question", {{"type", "string"}}},
                                {"use_cloud", {{"type", "boolean"}, {"default", false}}}
                            }},
                            {"required", {"question"}}
                        }}
                    },
                    {
                        {"name", "query_database"},
                        {"description", "Run a read-only SELECT query on a local SQLite DB or ODBC DSN (prefix odbc:)."},
                        {"inputSchema", {
                            {"type", "object"},
                            {"properties", {
                                {"dsn_or_path", {{"type", "string"}}},
                                {"sql", {{"type", "string"}}},
                                {"sanitize_for_cloud", {{"type", "boolean"}, {"default", true}}}
                            }},
                            {"required", {"dsn_or_path", "sql"}}
                        }}
                    }
                }}
            };
        } else if (method == "tools/call") {
            std::string tool = req["params"].value("name", "");
            json args = req["params"].value("arguments", json::object());
            PrivacyGuard guard(cfg.custom_redactions);
            std::string output;

            try {
                if (tool == "search_knowledge") {
                    bool sanitize = args.value("sanitize_for_cloud", true);
                    auto hits = store.search(args.at("query"), args.value("top_k", 5), !sanitize, {});
                    std::ostringstream oss;
                    for (const auto& h : hits) {
                        std::string body = sanitize ? guard.sanitize(h.content).sanitized_text : h.content;
                        oss << "Source: " << h.source << "\n" << body << "\n---\n";
                    }
                    output = oss.str().empty() ? "No matches found." : oss.str();
                } else if (tool == "ask_vault") {
                    output = run_rag_qa(args.at("question"), args.value("use_cloud", false), false, store, llm);
                } else if (tool == "query_database") {
                    std::string raw = Extractors::query_database_readonly(args.at("dsn_or_path"), args.at("sql"));
                    output = args.value("sanitize_for_cloud", true) ? guard.sanitize(raw).sanitized_text : raw;
                } else {
                    output = "Unknown tool: " + tool;
                }
            } catch (const std::exception& e) {
                output = std::string("Error: ") + e.what();
            }

            resp["result"] = {{"content", {{{"type", "text"}, {"text", output}}}}};
        } else {
            resp["error"] = {{"code", -32601}, {"message", "Method not found"}};
        }

        std::cout << resp.dump() << "\n" << std::flush;
    }
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cout << "VaultMCP v2.0.0 - Edge-First Local RAG, Web UI & MCP Server\n\n"
                  << "Usage:\n"
                  << "  vaultmcp ui [port] [--no-open]             Launch Built-in Local Web UI (default port 8080)\n"
                  << "  vaultmcp setup                             Install Ollama & select default local model\n"
                  << "  vaultmcp ingest <file|dir> [--local-only]  Index PDF/DOCX/XLSX/CSV/TXT/JSON/SQLite\n"
                  << "  vaultmcp ask \"<question>\" [--cloud] [--dry-run]\n"
                  << "  vaultmcp query-db <db|odbc:DSN> \"<SELECT ...>\"\n"
                  << "  vaultmcp mcp                               Start MCP stdio server\n";
        return 0;
    }

    std::string cmd = argv[1];
    if (cmd == "setup") {
        LlmClient::run_interactive_setup();
        return 0;
    }

    AppConfig cfg = AppConfig::load();
    RagStore store(vault_db_path());
    LlmClient llm(cfg);

    if (cmd == "ui") {
        int port = 8080;
        bool auto_open = true;
        for (int i = 2; i < argc; ++i) {
            std::string a = argv[i];
            if (a == "--no-open") auto_open = false;
            else {
                try { port = std::stoi(a); } catch (...) {}
            }
        }
        vault_ui::run_web_ui(store, llm, cfg, port, auto_open);
    } else if (cmd == "ingest" && argc >= 3) {
        bool local_only = (argc >= 4 && std::string(argv[3]) == "--local-only");
        ingest_path(Extractors::expand_tilde(argv[2]), local_only, store, llm);
    } else if (cmd == "ask" && argc >= 3) {
        bool use_cloud = (cfg.mode == "cloud");
        bool dry_run = false;
        for (int i = 3; i < argc; ++i) {
            if (std::string(argv[i]) == "--cloud") use_cloud = true;
            if (std::string(argv[i]) == "--dry-run") dry_run = true;
        }
        std::cout << run_rag_qa(argv[2], use_cloud, dry_run, store, llm) << "\n";
    } else if (cmd == "query-db" && argc >= 4) {
        std::cout << Extractors::query_database_readonly(argv[2], argv[3]) << "\n";
    } else if (cmd == "mcp") {
        run_mcp_server(store, llm, cfg);
    } else {
        std::cerr << "Invalid arguments. Run `vaultmcp` without arguments for help.\n";
        return 1;
    }
    return 0;
}
