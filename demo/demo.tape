# Record a crisp README demo GIF using Charmbracelet VHS:
#   brew install vhs
#   vhs demo/demo.tape

Output demo/demo.gif
Set Shell "bash"
Set FontSize 14
Set Width 1100
Set Height 660
Set Theme "Catppuccin Mocha"
Set Padding 18

Type "# VaultMCP v2.0: Edge-First C++17 Local RAG, Web UI & MCP Server"
Enter
Sleep 1s

Type "./build/vaultmcp ingest samples/sample_sales.csv"
Enter
Sleep 1.5s

Type "./build/vaultmcp ingest samples/confidential_hr.txt --local-only"
Enter
Sleep 1.5s

Type "./build/vaultmcp ask \"Summarize Q4 revenue and contact details\" --cloud --dry-run"
Enter
Sleep 3s

Type "# Launch the embedded Local Web UI anytime: vaultmcp ui"
Enter
Sleep 2s
