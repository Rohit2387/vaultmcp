#pragma once
#include <httplib.h>
#include <nlohmann/json.hpp>

#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include "extractors.hpp"
#include "llm_client.hpp"
#include "privacy_guard.hpp"
#include "rag_store.hpp"

using json = nlohmann::json;

namespace vault_ui {

static const char* kIndexHtml =
R"VAULTUI1(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8" />
<meta name="viewport" content="width=device-width, initial-scale=1.0" />
<title>VaultMCP — Edge AI, RAG &amp; MCP Console</title>
<style>
  :root {
    --bg: #0f172a; --panel: #1e293b; --panel2: #162032; --border: #334155;
    --text: #f1f5f9; --muted: #94a3b8; --accent: #10b981; --accent-dim: #064e3b;
    --warn: #f59e0b; --danger: #ef4444; --blue: #38bdf8;
  }
  * { box-sizing: border-box; }
  body { margin: 0; font-family: -apple-system, BlinkMacSystemFont, "SF Pro Text", "Segoe UI", sans-serif;
         background: var(--bg); color: var(--text); line-height: 1.5; }
  header { display: flex; align-items: center; justify-content: space-between; padding: 14px 24px;
           background: var(--panel2); border-bottom: 1px solid var(--border); flex-wrap: wrap; gap: 10px; }
  .brand { display: flex; align-items: center; gap: 10px; font-weight: 700; font-size: 18px; letter-spacing: -.01em; }
  .brand span.badge { font-size: 11px; padding: 2px 8px; border-radius: 999px; background: var(--accent-dim);
                      color: #6ee7b7; border: 1px solid #059669; font-weight: 600; }
  .status-row { display: flex; gap: 10px; flex-wrap: wrap; align-items: center; font-size: 12px; color: var(--muted); }
  .pill { padding: 4px 10px; border-radius: 999px; background: var(--panel); border: 1px solid var(--border); }
  .pill.ok { color: #6ee7b7; border-color: #059669; }
  .pill.warn { color: #fcd34d; border-color: #b45309; }
  nav { display: flex; gap: 6px; padding: 12px 24px 0; border-bottom: 1px solid var(--border); background: var(--panel2); flex-wrap: wrap; }
  nav button { background: transparent; border: none; color: var(--muted); padding: 10px 16px; cursor: pointer;
               font-size: 14px; font-weight: 600; border-bottom: 2px solid transparent; transition: .15s; }
  nav button:hover { color: var(--text); }
  nav button.active { color: var(--accent); border-bottom-color: var(--accent); }
  main { max-width: 1080px; margin: 22px auto; padding: 0 20px 60px; }
  .tab { display: none; }
  .tab.active { display: block; }
  .card { background: var(--panel); border: 1px solid var(--border); border-radius: 12px; padding: 18px; margin-bottom: 16px; }
  .card h3 { margin: 0 0 12px; font-size: 15px; display: flex; align-items: center; justify-content: space-between; gap: 8px; flex-wrap: wrap; }
  label { display: block; font-size: 12px; color: var(--muted); margin-bottom: 5px; font-weight: 600; }
  input[type=text], input[type=number], select, textarea {
    width: 100%; background: var(--bg); color: var(--text); border: 1px solid var(--border);
    border-radius: 8px; padding: 10px 12px; font-size: 14px; font-family: inherit;
  }
  textarea { resize: vertical; min-height: 82px; }
  textarea.code { font-family: ui-monospace, SFMono-Regular, Menlo, monospace; font-size: 12.5px; line-height: 1.45; }
  .row { display: flex; gap: 12px; flex-wrap: wrap; align-items: center; }
  .col { flex: 1; min-width: 220px; }
  button.btn { background: var(--accent); color: #022c22; border: none; border-radius: 8px; padding: 9px 15px;
               font-weight: 700; font-size: 13px; cursor: pointer; transition: .15s; }
  button.btn:hover { filter: brightness(1.1); }
  button.btn:disabled { opacity: .5; cursor: not-allowed; }
  button.btn-sec { background: var(--panel2); color: var(--text); border: 1px solid var(--border); }
  button.btn-danger { background: rgba(239,68,68,.15); color: #fca5a5; border: 1px solid rgba(239,68,68,.4); padding: 6px 10px; font-size: 12px; }
  .mode-switch { display: inline-flex; background: var(--bg); border: 1px solid var(--border); border-radius: 8px; padding: 3px; }
  .mode-switch button { background: transparent; border: none; color: var(--muted); padding: 6px 12px; border-radius: 6px;
                        cursor: pointer; font-size: 12px; font-weight: 600; }
  .mode-switch button.sel-local { background: var(--accent-dim); color: #6ee7b7; }
  .mode-switch button.sel-cloud { background: rgba(245,158,11,.2); color: #fcd34d; }
  .check { display: inline-flex; align-items: center; gap: 6px; font-size: 13px; color: var(--text); cursor: pointer; user-select: none; }
  .chat-log { display: flex; flex-direction: column; gap: 14px; margin-bottom: 16px; max-height: 55vh; overflow-y: auto; padding-right: 4px; }
  .msg { padding: 14px 16px; border-radius: 10px; border: 1px solid var(--border); }
  .msg.user { background: #172554; border-color: #1e40af; align-self: flex-end; max-width: 85%; }
  .msg.bot { background: var(--panel2); align-self: stretch; }
  .msg-meta { display: flex; gap: 8px; flex-wrap: wrap; font-size: 11px; color: var(--muted); margin-bottom: 8px; }
  .msg-body { white-space: pre-wrap; font-size: 14px; word-break: break-word; }
  .sources { margin-top: 10px; display: flex; gap: 6px; flex-wrap: wrap; }
  .src-chip { font-size: 11px; padding: 3px 8px; border-radius: 6px; background: var(--bg); border: 1px solid var(--border); color: var(--blue); }
  .dropzone { border: 2px dashed var(--border); border-radius: 10px; padding: 24px; text-align: center; cursor: pointer;
              background: rgba(15,23,42,.5); transition: .15s; }
  .dropzone.drag { border-color: var(--accent); background: rgba(16,185,129,.08); }
  table { width: 100%; border-collapse: collapse; font-size: 13px; }
  th, td { text-align: left; padding: 8px 10px; border-bottom: 1px solid var(--border); word-break: break-word; }
  th { color: var(--muted); font-size: 12px; font-weight: 600; background: var(--panel2); }
  .tag-local { background: rgba(239,68,68,.15); color: #fca5a5; border: 1px solid rgba(239,68,68,.35); padding: 2px 7px; border-radius: 6px; font-size: 11px; font-weight: 600; }
  .tag-ok { background: var(--accent-dim); color: #6ee7b7; border: 1px solid #059669; padding: 2px 7px; border-radius: 6px; font-size: 11px; font-weight: 600; }
  pre.box { background: var(--bg); border: 1px solid var(--border); border-radius: 8px; padding: 12px;
            overflow-x: auto; font-size: 12px; white-space: pre-wrap; margin: 10px 0 0; }
  .toast { position: fixed; bottom: 20px; right: 20px; background: var(--panel); border: 1px solid var(--accent);
           padding: 10px 16px; border-radius: 8px; font-size: 13px; display: none; z-index: 99; box-shadow: 0 8px 24px rgba(0,0,0,.4); }
</style>
</head>
<body>
<header>
  <div class="brand">VaultMCP <span class="badge">v2.0 Edge AI Console</span></div>
  <div class="status-row">
    <span class="pill" id="st-ollama">Checking Ollama...</span>
    <span class="pill" id="st-model">Model: —</span>
    <span class="pill" id="st-docs">Vault: 0 docs</span>
  </div>
</header>

<nav>
  <button class="active" onclick="showTab('chat', this)">Chat &amp; RAG</button>
  <button onclick="showTab('vault', this)">Knowledge Vault</button>
  <button onclick="showTab('db', this)">Database Explorer</button>
  <button onclick="showTab('settings', this)">Models &amp; Privacy</button>
</nav>

<main>
  <!-- TAB 1: CHAT & RAG -->
  <section id="tab-chat" class="tab active">
    <div class="card">
      <div class="chat-log" id="chat-log">
        <div class="msg bot">
          <div class="msg-meta"><span class="tag-ok">LOCAL EDGE DEFAULT</span><span>Zero-cloud RAG + MCP</span></div>
          <div class="msg-body">Query any indexed PDF, Word, Excel, CSV, JSON, or SQLite source completely locally via Ollama. Switch to Cloud mode anytime to test PrivacyGuard redaction and strict-local file isolation.</div>
        </div>
      </div>

      <div class="row" style="margin-bottom: 10px; justify-content: space-between;">
        <div class="row">
          <div class="mode-switch">
            <button id="btn-mode-local" class="sel-local" onclick="setAskMode(false)">Local AI (Offline)</button>
            <button id="btn-mode-cloud" onclick="setAskMode(true)">Cloud AI (Redacted)</button>
          </div>
          <label class="check" id="dry-run-wrap" style="display:none; margin:0;">
            <input type="checkbox" id="chk-dry-run" checked />
            Dry-Run Preview (inspect redacted payload before sending)
          </label>
        </div>
        <button class="btn btn-sec" onclick="clearChat()" style="padding:6px 10px; font-size:12px;">Clear Chat</button>
      </div>

      <div class="row" style="align-items: flex-end;">
        <div class="col">
          <textarea id="ask-input" placeholder="Ask about your local documents or connected databases (Cmd/Ctrl + Enter to send)..."></textarea>
        </div>
        <button class="btn" id="btn-ask" onclick="sendAsk()" style="height:44px; min-width:110px;">Send</button>
      </div>
    </div>
  </section>

  <!-- TAB 2: KNOWLEDGE VAULT -->
  <section id="tab-vault" class="tab">
    <div class="card">
      <h3>Add Files to Local Vault</h3>
      <label class="check" style="margin-bottom: 12px;">
        <input type="checkbox" id="chk-local-only" />
        <span><strong>Strict-Local Lock (--local-only)</strong> — Hard-block these files from ever leaving localhost, even when Cloud mode is active</span>
      </label>

      <div class="dropzone" id="dropzone" onclick="document.getElementById('file-picker').click()">
        <strong>Drop files here or click to browse</strong>
        <div style="font-size:12px; color:var(--muted); margin-top:4px;">Supports .pdf, .docx, .xlsx, .csv, .txt, .md, .json, .sqlite</div>
        <input type="file" id="file-picker" multiple style="display:none" onchange="uploadFiles(this.files)" />
      </div>

      <div class="row" style="margin-top: 14px;">
        <div class="col">
          <label>Or index a local file or folder path directly</label>
          <input type="text" id="ingest-path-input" placeholder="e.g. ~/Documents/Reports or samples/sample_sales.csv" />
        </div>
        <button class="btn" onclick="ingestLocalPath()" style="margin-top:18px;">Index Path</button>
      </div>
      <pre class="box" id="ingest-log" style="display:none;"></pre>
    </div>

    <div class="card">
      <h3>Indexed Sources <button class="btn btn-sec" onclick="loadVault()" style="padding:5px 10px; font-size:12px;">Refresh</button></h3>
      <table>
        <thead><tr><th>Source</th><th>Chunks</th><th>Privacy Policy</th><th>Action</th></tr></thead>
        <tbody id="vault-tbody"><tr><td colspan="4" style="color:var(--muted);">Loading...</td></tr></tbody>
      </table>
    </div>
  </section>

  <!-- TAB 3: DATABASE EXPLORER -->
  <section id="tab-db" class="tab">
    <div class="card">
      <h3>Read-Only SQL Explorer (SQLite &amp; ODBC)</h3>
      <div class="row" style="margin-bottom:10px;">
        <div class="col">
          <label>SQLite File Path or ODBC DSN (prefix with odbc:)</label>
          <input type="text" id="db-dsn" placeholder="~/.vaultmcp/vault.db" />
        </div>
      </div>
      <label>Read-Only SQL Query (SELECT / WITH / PRAGMA table_info only)</label>
      <textarea id="db-sql" class="code" style="min-height:70px;">SELECT id, source, local_only FROM chunks LIMIT 20</textarea>
      <div class="row" style="margin-top:10px; justify-content:space-between;">
        <label class="check" style="margin:0;">
          <input type="checkbox" id="db-sanitize" checked />
          Apply PrivacyGuard Redaction to output
        </label>
        <button class="btn" onclick="runDbQuery()">Run Read-Only Query</button>
      </div>
      <div id="db-meta" style="font-size:12px; color:var(--muted); margin-top:10px;"></div>
      <div style="overflow-x:auto; margin-top:10px;" id="db-result"></div>
    </div>
  </section>
)VAULTUI1"
R"VAULTUI2(  <!-- TAB 4: MODELS & PRIVACY SETTINGS -->
  <section id="tab-settings" class="tab">
    <div class="card">
      <h3>Local AI Runtime (Ollama — Default)</h3>
      <div class="row">
        <div class="col">
          <label>Active Local Chat Model</label>
          <select id="cfg-local-model"></select>
        </div>
        <div class="col">
          <label>Local Embedding Model</label>
          <input type="text" id="cfg-embed-model" />
        </div>
        <div class="col">
          <label>Ollama URL</label>
          <input type="text" id="cfg-local-url" />
        </div>
      </div>
      <div class="row" style="margin-top:12px;">
        <div class="col">
          <label>Pull a New Local Model from Ollama</label>
          <input type="text" id="pull-model-name" placeholder="e.g. llama3.2:3b, qwen2.5:7b, gemma3:12b, nomic-embed-text" />
        </div>
        <button class="btn btn-sec" id="btn-pull" onclick="pullModel()" style="margin-top:18px;">Pull Model</button>
      </div>
    </div>

    <div class="card">
      <h3>Optional Cloud Model &amp; Privacy Firewall</h3>
      <div class="row">
        <div class="col"><label>Cloud Base URL (OpenAI-compatible)</label><input type="text" id="cfg-cloud-url" /></div>
        <div class="col"><label>Cloud Path</label><input type="text" id="cfg-cloud-path" /></div>
        <div class="col"><label>Cloud Model</label><input type="text" id="cfg-cloud-model" /></div>
      </div>
      <div class="row" style="margin-top:10px;">
        <div class="col">
          <label>API Key Env Var Name (<span id="key-status">checking...</span>)</label>
          <input type="text" id="cfg-cloud-env" />
        </div>
        <div class="col">
          <label>Custom Confidential Terms to Redact (comma-separated)</label>
          <input type="text" id="cfg-custom-terms" placeholder="ProjectApollo, AcmeCorp, InternalCode" />
        </div>
      </div>
      <div class="row" style="margin-top:12px; justify-content:space-between;">
        <label class="check" style="margin:0;">
          <input type="checkbox" id="cfg-rehydrate" />
          Re-hydrate masked tags locally in final answer
        </label>
        <button class="btn" onclick="saveConfig()">Save Settings</button>
      </div>
    </div>

    <div class="card">
      <h3>Privacy Firewall Live Tester</h3>
      <textarea id="pg-input" placeholder="Paste text with emails, PAN, SSN, API keys, IPs, or custom terms to verify redaction..."></textarea>
      <div style="margin-top:8px;"><button class="btn btn-sec" onclick="testPrivacy()">Test Redaction</button></div>
      <pre class="box" id="pg-output" style="display:none;"></pre>
    </div>
  </section>
</main>

<div class="toast" id="toast"></div>

<script>
let useCloudMode = false;

function toast(msg) {
  const el = document.getElementById('toast');
  el.textContent = msg;
  el.style.display = 'block';
  clearTimeout(window._tt);
  window._tt = setTimeout(() => el.style.display = 'none', 3200);
}

function showTab(name, btn) {
  document.querySelectorAll('.tab').forEach(t => t.classList.remove('active'));
  document.querySelectorAll('nav button').forEach(b => b.classList.remove('active'));
  document.getElementById('tab-' + name).classList.add('active');
  btn.classList.add('active');
  if (name === 'vault') loadVault();
  if (name === 'settings') loadStatus();
}

function setAskMode(isCloud) {
  useCloudMode = isCloud;
  document.getElementById('btn-mode-local').className = isCloud ? '' : 'sel-local';
  document.getElementById('btn-mode-cloud').className = isCloud ? 'sel-cloud' : '';
  document.getElementById('dry-run-wrap').style.display = isCloud ? 'inline-flex' : 'none';
}

function esc(s) {
  return String(s).replace(/&/g,'&amp;').replace(/</g,'&lt;').replace(/>/g,'&gt;');
}

function renderHtmlTable(columns, rows) {
  if (!columns || !columns.length) return '';
  let tbl = '<table><thead><tr>' + columns.map(c => `<th>${esc(c)}</th>`).join('') + '</tr></thead><tbody>';
  tbl += rows.map(row => '<tr>' + row.map(cell => `<td>${esc(cell)}</td>`).join('') + '</tr>').join('');
  tbl += '</tbody></table>';
  return tbl;
}

async function loadStatus() {
  try {
    const r = await fetch('/api/status');
    const d = await r.json();

    const ol = document.getElementById('st-ollama');
    ol.textContent = d.ollama_ok ? 'Ollama: Connected' : 'Ollama: Offline';
    ol.className = 'pill ' + (d.ollama_ok ? 'ok' : 'warn');
    document.getElementById('st-model').textContent = 'Local: ' + d.config.local_model;
    document.getElementById('st-docs').textContent = `Vault: ${d.doc_count} files (${d.chunk_count} chunks)`;

    const sel = document.getElementById('cfg-local-model');
    sel.innerHTML = '';
    const models = new Set(d.ollama_models || []);
    models.add(d.config.local_model);
    models.forEach(m => {
      const opt = document.createElement('option');
      opt.value = m; opt.textContent = m;
      if (m === d.config.local_model) opt.selected = true;
      sel.appendChild(opt);
    });
    document.getElementById('cfg-embed-model').value = d.config.embed_model;
    document.getElementById('cfg-local-url').value = d.config.local_url;
    document.getElementById('cfg-cloud-url').value = d.config.cloud_url;
    document.getElementById('cfg-cloud-path').value = d.config.cloud_path;
    document.getElementById('cfg-cloud-model').value = d.config.cloud_model;
    document.getElementById('cfg-cloud-env').value = d.config.cloud_api_key_env;
    document.getElementById('cfg-rehydrate').checked = !!d.config.rehydrate_locally;
    document.getElementById('cfg-custom-terms').value = (d.config.custom_redactions || []).join(', ');
    document.getElementById('key-status').textContent = d.cloud_key_set ? 'env var SET' : 'env var NOT SET';
    document.getElementById('key-status').style.color = d.cloud_key_set ? '#6ee7b7' : '#fcd34d';
    if (!document.getElementById('db-dsn').value) {
      document.getElementById('db-dsn').value = d.vault_db_path;
    }
  } catch (e) {
    toast('Failed to fetch status: ' + e.message);
  }
}

function appendMsg(role, text, metaHtml, sources) {
  const log = document.getElementById('chat-log');
  const div = document.createElement('div');
  div.className = 'msg ' + role;
  let html = '';
  if (metaHtml) html += `<div class="msg-meta">${metaHtml}</div>`;
  html += `<div class="msg-body">${esc(text)}</div>`;
  if (sources && sources.length) {
    html += '<div class="sources">' + sources.map(s =>
      `<span class="src-chip">${s.local_only ? '[LOCKED] ' : ''}${esc(s.source)}</span>`
    ).join('') + '</div>';
  }
  div.innerHTML = html;
  log.appendChild(div);
  log.scrollTop = log.scrollHeight;
}

function clearChat() {
  document.getElementById('chat-log').innerHTML = '';
}

async function sendAsk() {
  const inp = document.getElementById('ask-input');
  const q = inp.value.trim();
  if (!q) return;
  const dryRun = useCloudMode && document.getElementById('chk-dry-run').checked;
  const btn = document.getElementById('btn-ask');

  appendMsg('user', q);
  inp.value = '';
  btn.disabled = true;
  btn.textContent = 'Thinking...';

  try {
    const r = await fetch('/api/ask', {
      method: 'POST',
      headers: {'Content-Type': 'application/json'},
      body: JSON.stringify({ question: q, use_cloud: useCloudMode, dry_run: dryRun })
    });
    const d = await r.json();
    let badge = d.used_cloud
      ? (d.dry_run
          ? `<span class="tag-local">DRY-RUN PREVIEW</span><span>${d.redacted_count} sensitive item(s) redacted &middot; local-only files excluded</span>`
          : `<span class="tag-local">CLOUD (${esc(d.model)})</span><span>${d.redacted_count} item(s) redacted</span>`)
      : `<span class="tag-ok">LOCAL (${esc(d.model)})</span><span>100% offline</span>`;
    appendMsg('bot', d.answer || d.error || 'No response', badge, d.sources || []);
  } catch (e) {
    appendMsg('bot', 'Request failed: ' + e.message);
  } finally {
    btn.disabled = false;
    btn.textContent = 'Send';
  }
}

document.getElementById('ask-input').addEventListener('keydown', e => {
  if ((e.metaKey || e.ctrlKey) && e.key === 'Enter') sendAsk();
});

async function loadVault() {
  const tb = document.getElementById('vault-tbody');
  try {
    const r = await fetch('/api/vault');
    const d = await r.json();
    if (!d.sources || !d.sources.length) {
      tb.innerHTML = '<tr><td colspan="4" style="color:var(--muted);">No files indexed yet. Drop a file above or enter a local path.</td></tr>';
      return;
    }
    tb.innerHTML = d.sources.map(s => `
      <tr>
        <td>${esc(s.source)}</td>
        <td>${s.chunks}</td>
        <td>${s.local_only ? '<span class="tag-local">Strict-Local</span>' : '<span class="tag-ok">Cloud-Eligible (Redacted)</span>'}</td>
        <td><button class="btn btn-danger" onclick="deleteSource(${JSON.stringify(s.source).replace(/"/g,'&quot;')})">Remove</button></td>
      </tr>
    `).join('');
  } catch (e) {
    tb.innerHTML = `<tr><td colspan="4">Error: ${esc(e.message)}</td></tr>`;
  }
}

async function uploadFiles(fileList) {
  const localOnly = document.getElementById('chk-local-only').checked ? '1' : '0';
  const log = document.getElementById('ingest-log');
  log.style.display = 'block';
  log.textContent = '';
  for (const file of fileList) {
    log.textContent += `Indexing ${file.name}...\n`;
    try {
      const r = await fetch(`/api/ingest/upload?filename=${encodeURIComponent(file.name)}&local_only=${localOnly}`, {
        method: 'POST', body: file
      });
      const d = await r.json();
      log.textContent += d.ok ? `[OK] ${d.source} (${d.chunks} chunks)\n` : `[Error] ${d.error}\n`;
    } catch (e) {
      log.textContent += `[Error] ${file.name}: ${e.message}\n`;
    }
  }
  loadVault();
  loadStatus();
}

async function ingestLocalPath() {
  const p = document.getElementById('ingest-path-input').value.trim();
  if (!p) return;
  const localOnly = document.getElementById('chk-local-only').checked;
  const log = document.getElementById('ingest-log');
  log.style.display = 'block';
  log.textContent = `Indexing ${p}...\n`;
  try {
    const r = await fetch('/api/ingest/path', {
      method: 'POST',
      headers: {'Content-Type': 'application/json'},
      body: JSON.stringify({ path: p, local_only: localOnly })
    });
    const d = await r.json();
    log.textContent = d.log || d.error || 'Done.';
    loadVault();
    loadStatus();
  } catch (e) {
    log.textContent = 'Error: ' + e.message;
  }
}

async function deleteSource(src) {
  await fetch('/api/vault/delete', {
    method: 'POST',
    headers: {'Content-Type': 'application/json'},
    body: JSON.stringify({ source: src })
  });
  toast('Removed ' + src);
  loadVault();
  loadStatus();
}

const dz = document.getElementById('dropzone');
dz.addEventListener('dragover', e => { e.preventDefault(); dz.classList.add('drag'); });
dz.addEventListener('dragleave', () => dz.classList.remove('drag'));
dz.addEventListener('drop', e => {
  e.preventDefault(); dz.classList.remove('drag');
  if (e.dataTransfer.files.length) uploadFiles(e.dataTransfer.files);
});

async function runDbQuery() {
  const dsn = document.getElementById('db-dsn').value.trim();
  const sql = document.getElementById('db-sql').value.trim();
  const sanitize = document.getElementById('db-sanitize').checked;
  const resDiv = document.getElementById('db-result');
  const meta = document.getElementById('db-meta');
  meta.textContent = 'Running query...';
  resDiv.innerHTML = '';
  try {
    const r = await fetch('/api/db/query', {
      method: 'POST',
      headers: {'Content-Type': 'application/json'},
      body: JSON.stringify({ dsn_or_path: dsn, sql, sanitize })
    });
    const d = await r.json();
    if (!d.ok) {
      meta.textContent = 'Blocked / Error: ' + d.error;
      return;
    }
    meta.textContent = `Returned ${d.rows.length} row(s) \u00b7 PrivacyGuard redacted ${d.redacted_count} item(s)`;
    resDiv.innerHTML = d.columns.length ? renderHtmlTable(d.columns, d.rows) : ('<pre class="box">' + esc(d.raw) + '</pre>');
  } catch (e) {
    meta.textContent = 'Error: ' + e.message;
  }
}

async function saveConfig() {
  const terms = document.getElementById('cfg-custom-terms').value
    .split(',').map(s => s.trim()).filter(Boolean);
  const payload = {
    local_model: document.getElementById('cfg-local-model').value,
    embed_model: document.getElementById('cfg-embed-model').value.trim(),
    local_url: document.getElementById('cfg-local-url').value.trim(),
    cloud_url: document.getElementById('cfg-cloud-url').value.trim(),
    cloud_path: document.getElementById('cfg-cloud-path').value.trim(),
    cloud_model: document.getElementById('cfg-cloud-model').value.trim(),
    cloud_api_key_env: document.getElementById('cfg-cloud-env').value.trim(),
    rehydrate_locally: document.getElementById('cfg-rehydrate').checked,
    custom_redactions: terms
  };
  const r = await fetch('/api/config', {
    method: 'POST', headers: {'Content-Type': 'application/json'}, body: JSON.stringify(payload)
  });
  const d = await r.json();
  toast(d.ok ? 'Settings saved to ~/.vaultmcp/config.json' : ('Error: ' + d.error));
  loadStatus();
}

async function pullModel() {
  const model = document.getElementById('pull-model-name').value.trim();
  if (!model) return;
  const btn = document.getElementById('btn-pull');
  btn.disabled = true; btn.textContent = 'Pulling...';
  toast('Pulling ' + model + ' via Ollama (check Terminal for progress)...');
  try {
    const r = await fetch('/api/ollama/pull', {
      method: 'POST', headers: {'Content-Type': 'application/json'}, body: JSON.stringify({ model })
    });
    const d = await r.json();
    toast(d.ok ? ('Model ready: ' + model) : ('Pull failed: ' + d.error));
    loadStatus();
  } finally {
    btn.disabled = false; btn.textContent = 'Pull Model';
  }
}

async function testPrivacy() {
  const txt = document.getElementById('pg-input').value;
  const r = await fetch('/api/privacy/test', {
    method: 'POST', headers: {'Content-Type': 'application/json'}, body: JSON.stringify({ text: txt })
  });
  const d = await r.json();
  const out = document.getElementById('pg-output');
  out.style.display = 'block';
  out.textContent = `Redacted ${d.redacted_count} sensitive item(s):\n\n${d.sanitized_text}`;
}

loadStatus();
loadVault();
</script>
</body>
</html>
)VAULTUI2";

static std::string sanitize_filename(const std::string& raw) {
    std::string base = std::filesystem::path(raw).filename().string();
    std::string clean;
    for (unsigned char c : base) {
        if (std::isalnum(c) || c == '.' || c == '_' || c == '-' || c == ' ')
            clean.push_back(static_cast<char>(c));
        else
            clean.push_back('_');
    }
    return clean.empty() ? "uploaded.txt" : clean;
}

static void parse_pipe_table(const std::string& raw, std::vector<std::string>& cols,
                             std::vector<std::vector<std::string>>& rows) {
    std::istringstream iss(raw);
    std::string line;
    auto split_pipe = [](const std::string& l) {
        std::vector<std::string> cells;
        size_t pos = 0;
        while (true) {
            size_t next = l.find(" | ", pos);
            if (next == std::string::npos) {
                cells.push_back(l.substr(pos));
                break;
            }
            cells.push_back(l.substr(pos, next - pos));
            pos = next + 3;
        }
        return cells;
    };
    bool first = true;
    while (std::getline(iss, line)) {
        if (line.empty()) continue;
        if (first) { cols = split_pipe(line); first = false; }
        else { rows.push_back(split_pipe(line)); }
    }
}

inline void run_web_ui(RagStore& store, LlmClient& llm, AppConfig& cfg,
                       int port = 8080, bool auto_open = true) {
    httplib::Server svr;
    svr.set_payload_max_length(100 * 1024 * 1024);
    std::mutex mu;

    svr.Get("/", [](const httplib::Request&, httplib::Response& res) {
        res.set_content(kIndexHtml, "text/html; charset=utf-8");
    });

    svr.Get("/api/status", [&](const httplib::Request&, httplib::Response& res) {
        std::lock_guard<std::mutex> lk(mu);
        std::vector<std::string> models;
        bool ollama_ok = llm.check_ollama_health(models);
        auto sources = store.list_sources();
        int total_chunks = 0;
        for (const auto& s : sources) total_chunks += s.chunk_count;
        bool key_set = (std::getenv(cfg.cloud_api_key_env.c_str()) != nullptr);

        json j = {
            {"ollama_ok", ollama_ok},
            {"ollama_models", models},
            {"doc_count", static_cast<int>(sources.size())},
            {"chunk_count", total_chunks},
            {"cloud_key_set", key_set},
            {"vault_db_path", store.path()},
            {"config", cfg.to_json()}
        };
        res.set_content(j.dump(), "application/json");
    });

    svr.Get("/api/vault", [&](const httplib::Request&, httplib::Response& res) {
        std::lock_guard<std::mutex> lk(mu);
        json arr = json::array();
        for (const auto& s : store.list_sources()) {
            arr.push_back({{"source", s.source}, {"chunks", s.chunk_count}, {"local_only", s.local_only}});
        }
        res.set_content(json({{"sources", arr}}).dump(), "application/json");
    });

    svr.Post("/api/vault/delete", [&](const httplib::Request& req, httplib::Response& res) {
        try {
            auto j = json::parse(req.body);
            std::lock_guard<std::mutex> lk(mu);
            store.delete_source(j.at("source").get<std::string>());
            res.set_content(json({{"ok", true}}).dump(), "application/json");
        } catch (const std::exception& e) {
            res.status = 400;
            res.set_content(json({{"ok", false}, {"error", e.what()}}).dump(), "application/json");
        }
    });

    svr.Post("/api/ingest/upload", [&](const httplib::Request& req, httplib::Response& res) {
        try {
            std::string fname = sanitize_filename(req.get_param_value("filename"));
            bool local_only = (req.get_param_value("local_only") == "1");

            std::filesystem::path tmp = std::filesystem::temp_directory_path() / ("vaultmcp_" + fname);
            {
                std::ofstream out(tmp, std::ios::binary);
                out.write(req.body.data(), static_cast<std::streamsize>(req.body.size()));
            }

            std::string text;
            try {
                text = Extractors::extract_file(tmp);
            } catch (...) {
                std::filesystem::remove(tmp);
                throw;
            }
            std::filesystem::remove(tmp);

            auto chunks = RagStore::chunk_text(text);
            std::string label = "upload://" + fname;
            {
                std::lock_guard<std::mutex> lk(mu);
                store.delete_source(label);
                for (const auto& ch : chunks) {
                    auto emb = llm.embed_local(ch);
                    store.add_chunk(label, ch, local_only, emb);
                }
            }
            res.set_content(json({{"ok", true}, {"source", label}, {"chunks", static_cast<int>(chunks.size())}}).dump(), "application/json");
        } catch (const std::exception& e) {
            res.status = 400;
            res.set_content(json({{"ok", false}, {"error", e.what()}}).dump(), "application/json");
        }
    });

    svr.Post("/api/ingest/path", [&](const httplib::Request& req, httplib::Response& res) {
        try {
            auto j = json::parse(req.body);
            std::string expanded = Extractors::expand_tilde(j.at("path").get<std::string>());
            bool local_only = j.value("local_only", false);
            std::filesystem::path target(expanded);
            if (!std::filesystem::exists(target)) {
                throw std::runtime_error("Path not found: " + expanded);
            }

            std::ostringstream log;
            auto index_one = [&](const std::filesystem::path& f) {
                try {
                    std::string text = Extractors::extract_file(f);
                    auto chunks = RagStore::chunk_text(text);
                    std::lock_guard<std::mutex> lk(mu);
                    store.delete_source(f.string());
                    for (const auto& ch : chunks) {
                        auto emb = llm.embed_local(ch);
                        store.add_chunk(f.string(), ch, local_only, emb);
                    }
                    log << "[Indexed] " << f.string() << " (" << chunks.size() << " chunks"
                        << (local_only ? ", STRICT-LOCAL" : "") << ")\n";
                } catch (const std::exception& e) {
                    log << "[Skipped] " << f.string() << ": " << e.what() << "\n";
                }
            };

            if (std::filesystem::is_directory(target)) {
                for (const auto& entry : std::filesystem::recursive_directory_iterator(target)) {
                    if (entry.is_regular_file()) index_one(entry.path());
                }
            } else {
                index_one(target);
            }
            res.set_content(json({{"ok", true}, {"log", log.str()}}).dump(), "application/json");
        } catch (const std::exception& e) {
            res.status = 400;
            res.set_content(json({{"ok", false}, {"error", e.what()}}).dump(), "application/json");
        }
    });

    svr.Post("/api/ask", [&](const httplib::Request& req, httplib::Response& res) {
        try {
            auto j = json::parse(req.body);
            std::string question = j.at("question").get<std::string>();
            bool use_cloud = j.value("use_cloud", false);
            bool dry_run = j.value("dry_run", false);

            std::vector<RetrievedChunk> hits;
            AppConfig cfg_copy;
            {
                std::lock_guard<std::mutex> lk(mu);
                auto q_emb = llm.embed_local(question);
                hits = store.search(question, 5, /*allow_local_only=*/!use_cloud, q_emb);
                cfg_copy = cfg;
            }

            std::ostringstream ctx;
            json src_arr = json::array();
            for (const auto& h : hits) {
                ctx << "Source: " << h.source << "\n" << h.content << "\n---\n";
                src_arr.push_back({{"source", h.source}, {"local_only", h.local_only}, {"score", h.score}});
            }
            if (hits.empty()) ctx << "(No matching local documents found.)\n";

            std::string sys = "Answer concisely using ONLY the provided context. Cite the Source filename.";
            std::string usr = "Context:\n" + ctx.str() + "\nQuestion: " + question;

            LlmClient local_llm(cfg_copy);
            auto chat_res = local_llm.chat_detailed(sys, usr, use_cloud, dry_run);

            json out = {
                {"answer", chat_res.reply},
                {"used_cloud", chat_res.used_cloud},
                {"dry_run", chat_res.dry_run},
                {"redacted_count", chat_res.redacted_count},
                {"model", chat_res.model_used},
                {"sources", src_arr}
            };
            res.set_content(out.dump(), "application/json");
        } catch (const std::exception& e) {
            res.status = 400;
            res.set_content(json({{"error", e.what()}}).dump(), "application/json");
        }
    });

    svr.Post("/api/db/query", [&](const httplib::Request& req, httplib::Response& res) {
        try {
            auto j = json::parse(req.body);
            std::string dsn = j.at("dsn_or_path").get<std::string>();
            std::string sql = j.at("sql").get<std::string>();
            bool sanitize = j.value("sanitize", true);

            std::string raw = Extractors::query_database_readonly(dsn, sql);
            int redacted = 0;
            if (sanitize) {
                std::lock_guard<std::mutex> lk(mu);
                PrivacyGuard guard(cfg.custom_redactions);
                auto rep = guard.sanitize(raw);
                raw = rep.sanitized_text;
                redacted = rep.redacted_count;
            }
            std::vector<std::string> cols;
            std::vector<std::vector<std::string>> rows;
            parse_pipe_table(raw, cols, rows);

            res.set_content(json({
                {"ok", true}, {"columns", cols}, {"rows", rows},
                {"raw", raw}, {"redacted_count", redacted}
            }).dump(), "application/json");
        } catch (const std::exception& e) {
            res.status = 400;
            res.set_content(json({{"ok", false}, {"error", e.what()}}).dump(), "application/json");
        }
    });

    svr.Post("/api/config", [&](const httplib::Request& req, httplib::Response& res) {
        try {
            auto j = json::parse(req.body);
            std::lock_guard<std::mutex> lk(mu);
            cfg.local_model = j.value("local_model", cfg.local_model);
            cfg.embed_model = j.value("embed_model", cfg.embed_model);
            cfg.local_url = j.value("local_url", cfg.local_url);
            cfg.cloud_url = j.value("cloud_url", cfg.cloud_url);
            cfg.cloud_path = j.value("cloud_path", cfg.cloud_path);
            cfg.cloud_model = j.value("cloud_model", cfg.cloud_model);
            cfg.cloud_api_key_env = j.value("cloud_api_key_env", cfg.cloud_api_key_env);
            cfg.rehydrate_locally = j.value("rehydrate_locally", cfg.rehydrate_locally);
            if (j.contains("custom_redactions")) {
                cfg.custom_redactions = j["custom_redactions"].get<std::vector<std::string>>();
            }
            cfg.save();
            llm.set_config(cfg);
            res.set_content(json({{"ok", true}}).dump(), "application/json");
        } catch (const std::exception& e) {
            res.status = 400;
            res.set_content(json({{"ok", false}, {"error", e.what()}}).dump(), "application/json");
        }
    });

    svr.Post("/api/ollama/pull", [&](const httplib::Request& req, httplib::Response& res) {
        try {
            auto j = json::parse(req.body);
            std::string model = j.at("model").get<std::string>();
            static const std::regex safe_model(R"(^[A-Za-z0-9._:/-]{1,80}$)");
            if (!std::regex_match(model, safe_model)) {
                throw std::runtime_error("Invalid model name format.");
            }
            int rc = std::system(("ollama pull " + model).c_str());
            if (rc != 0) throw std::runtime_error("ollama pull exited with code " + std::to_string(rc));
            res.set_content(json({{"ok", true}, {"model", model}}).dump(), "application/json");
        } catch (const std::exception& e) {
            res.status = 400;
            res.set_content(json({{"ok", false}, {"error", e.what()}}).dump(), "application/json");
        }
    });

    svr.Post("/api/privacy/test", [&](const httplib::Request& req, httplib::Response& res) {
        try {
            auto j = json::parse(req.body);
            std::lock_guard<std::mutex> lk(mu);
            PrivacyGuard guard(cfg.custom_redactions);
            auto rep = guard.sanitize(j.value("text", ""));
            res.set_content(json({
                {"sanitized_text", rep.sanitized_text},
                {"redacted_count", rep.redacted_count}
            }).dump(), "application/json");
        } catch (const std::exception& e) {
            res.status = 400;
            res.set_content(json({{"error", e.what()}}).dump(), "application/json");
        }
    });

    std::string url = "http://127.0.0.1:" + std::to_string(port);
    std::cout << "==============================================\n"
              << " VaultMCP v2.0 Edge Console running at: " << url << "\n"
              << " Bound strictly to 127.0.0.1 (localhost only)\n"
              << " Press Ctrl+C to stop.\n"
              << "==============================================\n" << std::flush;

    if (auto_open) {
#ifdef __APPLE__
        std::system(("open " + url + " >/dev/null 2>&1 &").c_str());
#elif _WIN32
        std::system(("start " + url).c_str());
#else
        std::system(("xdg-open " + url + " >/dev/null 2>&1 &").c_str());
#endif
    }

    if (!svr.listen("127.0.0.1", port)) {
        std::cerr << "Error: Could not bind to 127.0.0.1:" << port
                  << " (port already in use?). Try: vaultmcp ui 8081\n";
    }
}

} // namespace vault_ui
