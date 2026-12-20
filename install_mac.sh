#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "${SCRIPT_DIR}"

echo "=== VaultMCP v2.0 macOS Installer (Edge RAG + Web UI + MCP) ==="
echo "Working directory: ${SCRIPT_DIR}"

if ! xcode-select -p >/dev/null 2>&1; then
    echo "[!] Xcode Command Line Tools not found. Installing..."
    xcode-select --install
    echo "Re-run ./install_mac.sh after Command Line Tools finish installing."
    exit 1
fi

if ! command -v brew >/dev/null 2>&1; then
    echo "[!] Homebrew not found. Install it from https://brew.sh and re-run."
    exit 1
fi

echo "[1/5] Checking dependencies (cmake, openssl@3, poppler)..."
brew install cmake openssl@3 poppler

ODBC_FLAG="-DUSE_ODBC=OFF"
RUN_SETUP="auto"
for arg in "$@"; do
    [[ "$arg" == "--with-odbc" ]] && { brew install unixodbc; ODBC_FLAG="-DUSE_ODBC=ON"; }
    [[ "$arg" == "--setup" ]] && RUN_SETUP="yes"
    [[ "$arg" == "--skip-setup" ]] && RUN_SETUP="no"
done

echo "[2/5] Configuring & compiling vaultmcp (Release)..."
touch CMakeLists.txt src/main.cpp include/*.hpp tests/*.cpp
OPENSSL_DIR="$(brew --prefix openssl@3)"
cmake -B build \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
    -DOPENSSL_ROOT_DIR="${OPENSSL_DIR}" \
    ${ODBC_FLAG}
cmake --build build --clean-first -j "$(sysctl -n hw.ncpu)"

echo "[3/5] Running C++ unit tests..."
ctest --test-dir build --output-on-failure

echo "[4/5] Installing vaultmcp binary..."
if [[ -w /usr/local/bin ]]; then
    cp build/vaultmcp /usr/local/bin/vaultmcp
    BIN_PATH="/usr/local/bin/vaultmcp"
    [[ -f "${HOME}/.local/bin/vaultmcp" ]] && cp build/vaultmcp "${HOME}/.local/bin/vaultmcp"
else
    mkdir -p "${HOME}/.local/bin"
    cp build/vaultmcp "${HOME}/.local/bin/vaultmcp"
    BIN_PATH="${HOME}/.local/bin/vaultmcp"
    if [[ ":$PATH:" != *":${HOME}/.local/bin:"* ]]; then
        echo ""
        echo "Note: Add ~/.local/bin to your PATH if not already set:"
        echo '  echo '\''export PATH="$HOME/.local/bin:$PATH"'\'' >> ~/.zshrc && source ~/.zshrc'
        echo ""
    fi
fi

echo "[OK] Installed: ${BIN_PATH}"
"${BIN_PATH}" | head -n 6

if [[ "$RUN_SETUP" == "yes" ]] || { [[ "$RUN_SETUP" == "auto" ]] && [[ ! -f "${HOME}/.vaultmcp/config.json" ]]; }; then
    echo "[5/5] Launching local AI model setup wizard..."
    "${BIN_PATH}" setup
else
    echo "[5/5] Existing ~/.vaultmcp/config.json detected (skipping setup wizard; run 'vaultmcp setup' anytime)."
fi

echo ""
echo "Ready! Run the end-to-end demo or launch the Local Web UI:"
echo "  ./demo/run_demo.sh"
echo "  vaultmcp ui"
