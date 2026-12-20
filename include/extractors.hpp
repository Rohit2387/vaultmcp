#pragma once
#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#include <miniz.h>
#include <sqlite3.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef USE_ODBC
#include <sql.h>
#include <sqlext.h>
#endif

namespace fs = std::filesystem;

class Extractors {
public:
    static std::string expand_tilde(const std::string& p) {
        if (!p.empty() && p[0] == '~' && (p.size() == 1 || p[1] == '/')) {
            const char* home = std::getenv("HOME");
#ifdef _WIN32
            if (!home) home = std::getenv("USERPROFILE");
#endif
            if (home) return std::string(home) + p.substr(1);
        }
        return p;
    }

    static std::string extract_file(const fs::path& path) {
        std::string ext = path.extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

        if (ext == ".txt" || ext == ".md" || ext == ".json" || ext == ".log" || ext == ".yaml" || ext == ".yml")
            return read_plain(path);
        if (ext == ".csv")  return extract_csv(path);
        if (ext == ".docx") return extract_docx(path);
        if (ext == ".xlsx") return extract_xlsx(path);
        if (ext == ".pdf")  return extract_pdf(path);
        if (ext == ".db" || ext == ".sqlite" || ext == ".sqlite3")
            return extract_sqlite_summary(path.string());

        throw std::runtime_error("Unsupported file format: " + ext);
    }

    static std::string query_database_readonly(const std::string& dsn_or_path, const std::string& sql) {
        if (!is_safe_readonly_sql(sql)) {
            throw std::runtime_error("Blocked non-read-only SQL query. Only single SELECT/WITH/PRAGMA statements are allowed.");
        }
        if (dsn_or_path.rfind("odbc:", 0) == 0) {
#ifdef USE_ODBC
            return query_odbc(dsn_or_path.substr(5), sql);
#else
            throw std::runtime_error("ODBC support not enabled. Rebuild with -DUSE_ODBC=ON.");
#endif
        }
        return query_sqlite(expand_tilde(dsn_or_path), sql);
    }

private:
    static std::string read_plain(const fs::path& p) {
        std::ifstream f(p);
        if (!f) throw std::runtime_error("Cannot open file: " + p.string());
        std::ostringstream ss;
        ss << f.rdbuf();
        return ss.str();
    }

    static std::vector<std::string> split_csv_row(const std::string& row) {
        std::vector<std::string> cells;
        std::string cur;
        bool in_quotes = false;
        for (size_t i = 0; i < row.size(); ++i) {
            char c = row[i];
            if (c == '"') {
                if (in_quotes && i + 1 < row.size() && row[i + 1] == '"') { cur.push_back('"'); ++i; }
                else in_quotes = !in_quotes;
            } else if (c == ',' && !in_quotes) {
                cells.push_back(cur);
                cur.clear();
            } else if (c != '\r') {
                cur.push_back(c);
            }
        }
        cells.push_back(cur);
        return cells;
    }

    static std::string extract_csv(const fs::path& p) {
        std::ifstream f(p);
        if (!f) throw std::runtime_error("Cannot open CSV: " + p.string());
        std::string header, line;
        if (!std::getline(f, header)) return "";
        auto cols = split_csv_row(header);
        std::ostringstream out;
        int row_num = 1;
        while (std::getline(f, line)) {
            if (line.empty()) continue;
            auto vals = split_csv_row(line);
            out << "Row " << row_num++ << ": ";
            for (size_t i = 0; i < vals.size(); ++i) {
                std::string col = (i < cols.size()) ? cols[i] : ("Col" + std::to_string(i + 1));
                out << col << "=" << vals[i] << (i + 1 < vals.size() ? " | " : "");
            }
            out << "\n";
        }
        return out.str();
    }

    static std::string read_zip_entry(const std::string& zip_path, const std::string& entry) {
        mz_zip_archive zip{};
        if (!mz_zip_reader_init_file(&zip, zip_path.c_str(), 0)) return "";
        size_t sz = 0;
        void* data = mz_zip_reader_extract_file_to_heap(&zip, entry.c_str(), &sz, 0);
        std::string content;
        if (data) {
            content.assign(static_cast<char*>(data), sz);
            mz_free(data);
        }
        mz_zip_reader_end(&zip);
        return content;
    }

    static std::string decode_xml_entities(std::string s) {
        auto repl = [&](const std::string& from, const std::string& to) {
            size_t pos = 0;
            while ((pos = s.find(from, pos)) != std::string::npos) {
                s.replace(pos, from.size(), to);
                pos += to.size();
            }
        };
        repl("&amp;", "&"); repl("&lt;", "<"); repl("&gt;", ">");
        repl("&quot;", "\""); repl("&apos;", "'");
        return s;
    }

    static std::string extract_docx(const fs::path& p) {
        std::string xml = read_zip_entry(p.string(), "word/document.xml");
        if (xml.empty()) throw std::runtime_error("Invalid DOCX: word/document.xml not found");

        std::string out;
        out.reserve(xml.size() / 2);
        size_t i = 0;
        while (i < xml.size()) {
            if (xml[i] == '<') {
                size_t close = xml.find('>', i);
                if (close == std::string::npos) break;
                std::string tag = xml.substr(i + 1, close - i - 1);
                if (tag == "/w:p" || tag == "w:br/" || tag == "w:br /") out.push_back('\n');
                else if (tag.rfind("w:tab", 0) == 0) out.push_back('\t');
                i = close + 1;
            } else {
                size_t next = xml.find('<', i);
                if (next == std::string::npos) next = xml.size();
                out.append(xml, i, next - i);
                i = next;
            }
        }
        return decode_xml_entities(out);
    }

    static std::vector<std::string> find_xml_blocks(const std::string& xml, const std::string& tag_name) {
        std::vector<std::string> blocks;
        std::string open_prefix = "<" + tag_name;
        std::string close_tag = "</" + tag_name + ">";
        size_t pos = 0;
        while ((pos = xml.find(open_prefix, pos)) != std::string::npos) {
            char next_ch = (pos + open_prefix.size() < xml.size()) ? xml[pos + open_prefix.size()] : '\0';
            if (next_ch != '>' && next_ch != ' ' && next_ch != '/') {
                pos += open_prefix.size();
                continue;
            }
            size_t gt = xml.find('>', pos);
            if (gt == std::string::npos) break;
            if (gt > 0 && xml[gt - 1] == '/') { pos = gt + 1; continue; }
            size_t end = xml.find(close_tag, gt + 1);
            if (end == std::string::npos) break;
            blocks.push_back(xml.substr(gt + 1, end - gt - 1));
            pos = end + close_tag.size();
        }
        return blocks;
    }

    static std::string extract_xlsx(const fs::path& p) {
        std::string shared_xml = read_zip_entry(p.string(), "xl/sharedStrings.xml");
        std::vector<std::string> shared;
        for (const auto& si_body : find_xml_blocks(shared_xml, "si")) {
            std::string combined;
            for (const auto& t_val : find_xml_blocks(si_body, "t")) combined += t_val;
            shared.push_back(decode_xml_entities(combined));
        }

        std::ostringstream out;
        for (int s = 1; s <= 32; ++s) {
            std::string sheet = read_zip_entry(p.string(), "xl/worksheets/sheet" + std::to_string(s) + ".xml");
            if (sheet.empty()) break;
            out << "=== Sheet " << s << " ===\n";

            for (const auto& row_body : find_xml_blocks(sheet, "row")) {
                bool first = true;
                size_t pos = 0;
                while ((pos = row_body.find("<c", pos)) != std::string::npos) {
                    char nc = (pos + 2 < row_body.size()) ? row_body[pos + 2] : '\0';
                    if (nc != ' ' && nc != '>') { pos += 2; continue; }
                    size_t gt = row_body.find('>', pos);
                    if (gt == std::string::npos) break;
                    if (row_body[gt - 1] == '/') { pos = gt + 1; continue; }
                    std::string attrs = row_body.substr(pos + 2, gt - (pos + 2));
                    size_t end = row_body.find("</c>", gt + 1);
                    if (end == std::string::npos) break;
                    std::string cbody = row_body.substr(gt + 1, end - gt - 1);
                    pos = end + 4;

                    std::string val;
                    auto v_blocks = find_xml_blocks(cbody, "v");
                    if (!v_blocks.empty()) {
                        val = v_blocks[0];
                        if (attrs.find("t=\"s\"") != std::string::npos) {
                            try {
                                size_t idx = std::stoul(val);
                                if (idx < shared.size()) val = shared[idx];
                            } catch (...) {}
                        }
                    } else {
                        for (const auto& tb : find_xml_blocks(cbody, "t")) val += decode_xml_entities(tb);
                    }

                    if (!val.empty()) {
                        if (!first) out << " | ";
                        out << val;
                        first = false;
                    }
                }
                if (!first) out << "\n";
            }
        }
        return out.str();
    }

    static std::string extract_pdf(const fs::path& p) {
        std::string safe = p.string();
        std::string escaped;
        for (char c : safe) {
            if (c == '\'') escaped += "'\\''";
            else escaped += c;
        }
#ifdef _WIN32
        std::string cmd = "pdftotext \"" + safe + "\" -";
        FILE* pipe = _popen(cmd.c_str(), "r");
#else
        std::string cmd = "pdftotext '" + escaped + "' - 2>/dev/null";
        FILE* pipe = popen(cmd.c_str(), "r");
#endif
        if (!pipe) throw std::runtime_error("Failed to invoke pdftotext. Install poppler: brew install poppler");
        std::string text;
        char buf[4096];
        while (fgets(buf, sizeof(buf), pipe)) text += buf;
#ifdef _WIN32
        int rc = _pclose(pipe);
#else
        int rc = pclose(pipe);
#endif
        if (rc != 0 && text.empty()) {
            throw std::runtime_error("pdftotext unavailable or unreadable PDF. Run: brew install poppler");
        }
        return text;
    }

    static bool is_safe_readonly_sql(const std::string& sql) {
        std::string s = sql;
        size_t start = s.find_first_not_of(" \t\r\n");
        if (start == std::string::npos) return false;
        s.erase(0, start);
        std::string upper = s;
        std::transform(upper.begin(), upper.end(), upper.begin(),
                       [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
        bool allowed_prefix = (upper.rfind("SELECT", 0) == 0 || upper.rfind("WITH", 0) == 0 ||
                               upper.rfind("PRAGMA TABLE_INFO", 0) == 0);
        size_t semi = upper.find(';');
        bool stacked = (semi != std::string::npos && upper.find_first_not_of(" \t\r\n", semi + 1) != std::string::npos);
        return allowed_prefix && !stacked;
    }

    static std::string query_sqlite(const std::string& db_path, const std::string& sql) {
        sqlite3* db = nullptr;
        if (sqlite3_open_v2(db_path.c_str(), &db, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) {
            std::string err = db ? sqlite3_errmsg(db) : "Cannot open SQLite DB";
            if (db) sqlite3_close(db);
            throw std::runtime_error(err);
        }
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
            std::string err = sqlite3_errmsg(db);
            sqlite3_close(db);
            throw std::runtime_error(err);
        }
        std::ostringstream out;
        int cols = sqlite3_column_count(stmt);
        for (int i = 0; i < cols; ++i) {
            const char* cname = sqlite3_column_name(stmt, i);
            out << (i ? " | " : "") << (cname ? cname : "");
        }
        out << "\n";
        int rows = 0;
        while (sqlite3_step(stmt) == SQLITE_ROW && rows++ < 500) {
            for (int i = 0; i < cols; ++i) {
                const unsigned char* val = sqlite3_column_text(stmt, i);
                out << (i ? " | " : "") << (val ? reinterpret_cast<const char*>(val) : "NULL");
            }
            out << "\n";
        }
        sqlite3_finalize(stmt);
        sqlite3_close(db);
        return out.str();
    }

    static std::string extract_sqlite_summary(const std::string& db_path) {
        return "Database Schema:\n" +
               query_sqlite(db_path, "SELECT name, sql FROM sqlite_master WHERE type='table'");
    }

#ifdef USE_ODBC
    static std::string query_odbc(const std::string& conn_str, const std::string& sql) {
        SQLHENV env; SQLHDBC dbc; SQLHSTMT stmt;
        SQLAllocHandle(SQL_HANDLE_ENV, SQL_NULL_HANDLE, &env);
        SQLSetEnvAttr(env, SQL_ATTR_ODBC_VERSION, (void*)SQL_OV_ODBC3, 0);
        SQLAllocHandle(SQL_HANDLE_DBC, env, &dbc);
        SQLSetConnectAttr(dbc, SQL_ATTR_ACCESS_MODE, (SQLPOINTER)SQL_MODE_READ_ONLY, 0);

        if (!SQL_SUCCEEDED(SQLDriverConnect(dbc, nullptr, (SQLCHAR*)conn_str.c_str(), SQL_NTS,
                                            nullptr, 0, nullptr, SQL_DRIVER_NOPROMPT))) {
            SQLFreeHandle(SQL_HANDLE_DBC, dbc); SQLFreeHandle(SQL_HANDLE_ENV, env);
            throw std::runtime_error("ODBC connection failed");
        }
        SQLAllocHandle(SQL_HANDLE_STMT, dbc, &stmt);
        std::ostringstream out;
        if (SQL_SUCCEEDED(SQLExecDirect(stmt, (SQLCHAR*)sql.c_str(), SQL_NTS))) {
            SQLSMALLINT cols = 0;
            SQLNumResultCols(stmt, &cols);
            for (SQLSMALLINT i = 1; i <= cols; ++i) {
                SQLCHAR cname[128] = {};
                SQLSMALLINT clen = 0;
                SQLDescribeCol(stmt, i, cname, sizeof(cname), &clen, nullptr, nullptr, nullptr, nullptr);
                out << (i > 1 ? " | " : "") << (clen > 0 ? reinterpret_cast<char*>(cname) : ("col_" + std::to_string(i)));
            }
            out << "\n";
            int rows = 0;
            while (SQL_SUCCEEDED(SQLFetch(stmt)) && rows++ < 500) {
                for (SQLSMALLINT i = 1; i <= cols; ++i) {
                    char buf[1024] = {};
                    SQLLEN ind = 0;
                    SQLGetData(stmt, i, SQL_C_CHAR, buf, sizeof(buf), &ind);
                    out << (i > 1 ? " | " : "") << (ind == SQL_NULL_DATA ? "NULL" : buf);
                }
                out << "\n";
            }
        }
        SQLFreeHandle(SQL_HANDLE_STMT, stmt);
        SQLDisconnect(dbc);
        SQLFreeHandle(SQL_HANDLE_DBC, dbc);
        SQLFreeHandle(SQL_HANDLE_ENV, env);
        return out.str();
    }
#endif
};
