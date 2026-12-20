# VaultMCP — Edge-First Local RAG, Privacy Firewall & MCP Server in C++17

[![CI Build & Test](https://github.com/Rohit2387/vaultmcp/actions/workflows/ci.yml/badge.svg)](https://github.com/Rohit2387/vaultmcp/actions/workflows/ci.yml)
[![License: Apache 2.0](https://img.shields.io/badge/License-Apache_2.0-emerald.svg)](LICENSE)
[![C++17](https://img.shields.io/badge/C%2B%2B-17-blue.svg)]()

**VaultMCP** is a single-binary, edge-native C++17 runtime for private AI over your local and enterprise data. Connect to **any data source** (CSV, Excel `.xlsx`, Word `.docx`, PDF, JSON, Markdown/TXT, SQLite, or PostgreSQL/MySQL/MSSQL/Oracle via ODBC), query everything with a **local-first hybrid RAG engine**, enforce a **deterministic Privacy Firewall**, and expose governed tools over **Model Context Protocol (MCP)**—without Python, JVM, Docker, or cloud lock-in.

> **Vision:** Bring data indexing, PII/secret redaction, and AI retrieval all the way to the **edge**—laptops, air-gapped workstations, factory gateways, and branch servers—so sensitive data never has to leave localhost.

<!-- Uncomment after recording with: vhs demo/demo.tape -->
<!-- ![VaultMCP Demo](demo/demo.gif) -->

---

## Architecture

```text
  Any Data Source (Edge / Local / Enterprise)
  ┌─────────────────────────────────────────────────────────────────────┐
  │  CSV  │  XLSX (native ZIP+XML)  │  DOCX  │  PDF  │  JSON  │ SQLite  │
  │  PostgreSQL / MySQL / SQL Server / Oracle (Read-Only ODBC)          │
  └───────────────────────────────┬─────────────────────────────────────┘
                                  ▼
  ┌─────────────────────────────────────────────────────────────────────┐
  │                 VaultMCP Single C++17 Edge Binary                   │
  │                                                                     │
  │  1. Local Hybrid RAG Engine (SQLite FTS5 BM25 + Vector Embeddings)  │
  │     • Single local file (~/.vaultmcp/vault.db)                      │
  │     • Works immediately even without an embedding model             │
  │                                                                     │
  │  2. Deterministic Privacy Firewall (PrivacyGuard)                   │
  │     • Regex (JWT, API keys, Email, PAN, SSN, Aadhaar, Phone, IPv4)  │
  │     • Luhn credit-card validation + Shannon entropy secret scanner  │
  │     • Hard SQL isolation for --local-only documents                 │
  │                                                                     │
  │  3. Three Interfaces in One Binary                                  │
  │     • CLI:    vaultmcp ingest | ask | query-db | setup              │
  │     • Web UI: vaultmcp ui  (127.0.0.1:8080, 4-tab Local Console)    │
  │     • MCP:    vaultmcp mcp (JSON-RPC 2.0 stdio for Claude / Cursor) │
  └───────────────┬───────────────────────────────────────┬─────────────┘
                  │ Default (100% Offline)                │ Optional (--cloud)
                  ▼                                       ▼
          Local Ollama / llama.cpp                Redacted Payload Only
          (qwen2.5, llama3.2, gemma3)            + Optional Local Re-hydration
```

---

## Key Capabilities

| Capability | Details |
| :--- | :--- |
| **Edge-Native Single Binary** | Pure C++17 + embedded SQLite FTS5 + `miniz` + `cpp-httplib`. Zero Python/Node/JVM runtime footprint. |
| **Connect Any Data** | Native `.csv`, `.xlsx`, `.docx`, `.json`, `.txt`/`.md`, `.sqlite`; local `pdftotext` for `.pdf`; optional `-DUSE_ODBC=ON` for PostgreSQL, MySQL, Oracle, and SQL Server. |
| **Local-First AI + Self-Setup** | Defaults to local **Ollama** models with an interactive `vaultmcp setup` wizard right inside the binary. |
| **Privacy Firewall** | Optional cloud mode runs deterministic PII/secret redaction + `--dry-run` payload inspection + hard `--local-only` document blocking. |
| **Embedded 4-Tab Web Console** | Run `vaultmcp ui` to open a localhost-only (`127.0.0.1`) UI with **Chat & RAG**, **Knowledge Vault**, **Database Explorer**, and **Models & Privacy**. |
| **MCP Server Built-In** | Exposes `search_knowledge`, `ask_vault`, and `query_database` over standard MCP `stdio`. |

---

## 60-Second Quickstart (macOS & Linux)

### macOS (One-Command Installer)
```bash
git clone https://github.com/Rohit2387/vaultmcp.git
cd vaultmcp
chmod +x install_mac.sh
./install_mac.sh
```
*(Add `--with-odbc` for PostgreSQL/MySQL/SQL Server/Oracle support.)*

### Linux (Ubuntu / Debian / ARM64 Edge)
```bash
sudo apt-get update && sudo apt-get install -y cmake g++ libsqlite3-dev libssl-dev poppler-utils
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5
cmake --build build -j
ctest --test-dir build --output-on-failure
```

---

## Run the End-to-End Edge Demo

```bash
chmod +x demo/run_demo.sh
./demo/run_demo.sh
```

The demo executes a full edge workflow completely locally:
1. **Indexes** `samples/sample_sales.csv` and a strict-local confidential file (`samples/confidential_hr.txt --local-only`).
2. **Verifies the Privacy Firewall** via `--cloud --dry-run` (proving `--local-only` files are excluded and emails/PII are masked locally).
3. **Tests the MCP Server** over JSON-RPC `stdio` with redacted search output.

---

## Launch the Built-in Local Web UI

```bash
vaultmcp ui
```

Opens **`http://127.0.0.1:8080`** automatically (bound strictly to localhost):
* **Chat & RAG:** Local offline Q&A by default; toggle Cloud + Dry-Run Preview per prompt.
* **Knowledge Vault:** Drag-and-drop files or index local folders with per-file **Strict-Local Lock**.
* **Database Explorer:** Run read-only SQL against SQLite or ODBC DSNs with live redaction.
* **Models & Privacy:** Pull/switch Ollama models, add custom redaction terms, and live-test `PrivacyGuard`.

---

## Connect to Claude Desktop / Cursor (MCP)

Add to `~/Library/Application Support/Claude/claude_desktop_config.json` (or Cursor MCP settings):

```json
{
  "mcpServers": {
    "vaultmcp": {
      "command": "/usr/local/bin/vaultmcp",
      "args": ["mcp"]
    }
  }
}
```

Exposed MCP tools:
* `search_knowledge` — Hybrid BM25 + local vector search with automatic PrivacyGuard redaction.
* `ask_vault` — Local-first RAG Q&A.
* `query_database` — Read-only SQLite / ODBC querying with redaction.

---

## License

Apache License 2.0 — see [LICENSE](LICENSE).
