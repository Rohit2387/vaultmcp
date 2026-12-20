#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "${SCRIPT_DIR}"

BIN="${SCRIPT_DIR}/build/vaultmcp"
if [[ ! -x "${BIN}" ]]; then
    BIN="$(command -v vaultmcp || true)"
fi
if [[ -z "${BIN}" ]]; then
    echo "vaultmcp binary not found. Run ./install_mac.sh (or cmake --build build) first."
    exit 1
fi

echo "================================================================"
echo " VaultMCP v2.0 — Edge-First Local RAG, Privacy & MCP Live Demo"
echo "================================================================"
echo ""

echo "[1/4] Indexing standard sales dataset (samples/sample_sales.csv)..."
"${BIN}" ingest samples/sample_sales.csv
echo ""

echo "[2/4] Indexing STRICT-LOCAL confidential file (samples/confidential_hr.txt --local-only)..."
"${BIN}" ingest samples/confidential_hr.txt --local-only
echo ""

echo "[3/4] Verifying Privacy Firewall before optional Cloud egress (--cloud --dry-run)..."
echo "      (confidential_hr.txt is hard-blocked; emails/PII are masked locally)"
"${BIN}" ask "Summarize Q4 revenue, contact emails, and bonus policy" --cloud --dry-run
echo ""

echo "[4/4] Testing MCP JSON-RPC 2.0 server (tools/list + read-only SQLite query)..."
printf '%s\n%s\n' \
  '{"jsonrpc":"2.0","id":1,"method":"tools/list"}' \
  '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"search_knowledge","arguments":{"query":"Q4 revenue","sanitize_for_cloud":true}}}' \
  | "${BIN}" mcp
echo ""
echo "================================================================"
echo " Demo complete! Next: launch the 4-tab Local Web UI with:"
echo "   ${BIN} ui"
echo "================================================================"
