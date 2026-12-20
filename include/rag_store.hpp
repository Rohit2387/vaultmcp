#pragma once
#include <sqlite3.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

struct RetrievedChunk {
    int id = 0;
    std::string source;
    std::string content;
    bool local_only = false;
    double score = 0.0;
};

struct SourceSummary {
    std::string source;
    int chunk_count = 0;
    bool local_only = false;
};

class RagStore {
public:
    explicit RagStore(const std::string& db_path) : db_path_(db_path) {
        if (sqlite3_open(db_path.c_str(), &db_) != SQLITE_OK) {
            throw std::runtime_error("Failed to open vault DB: " + db_path);
        }
        sqlite3_busy_timeout(db_, 5000);
        const char* init_sql = R"SQL(
            CREATE TABLE IF NOT EXISTS chunks (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                source TEXT NOT NULL,
                local_only INTEGER NOT NULL DEFAULT 0,
                content TEXT NOT NULL,
                embedding BLOB
            );
            CREATE VIRTUAL TABLE IF NOT EXISTS chunks_fts USING fts5(
                chunk_id UNINDEXED,
                source,
                content
            );
        )SQL";
        char* err = nullptr;
        if (sqlite3_exec(db_, init_sql, nullptr, nullptr, &err) != SQLITE_OK) {
            std::string msg = err ? err : "SQLite init error";
            sqlite3_free(err);
            throw std::runtime_error(msg);
        }
    }

    ~RagStore() { if (db_) sqlite3_close(db_); }

    const std::string& path() const { return db_path_; }

    static std::vector<std::string> chunk_text(const std::string& text,
                                               size_t chunk_size = 900,
                                               size_t overlap = 150) {
        std::vector<std::string> chunks;
        if (text.empty()) return chunks;
        size_t pos = 0;
        while (pos < text.size()) {
            size_t len = std::min(chunk_size, text.size() - pos);
            chunks.push_back(text.substr(pos, len));
            if (pos + len >= text.size()) break;
            pos += (chunk_size - overlap);
        }
        return chunks;
    }

    void add_chunk(const std::string& source, const std::string& content,
                   bool local_only, const std::vector<float>& embedding = {}) {
        sqlite3_stmt* st = nullptr;
        sqlite3_prepare_v2(db_, "INSERT INTO chunks(source, local_only, content, embedding) VALUES(?,?,?,?)", -1, &st, nullptr);
        sqlite3_bind_text(st, 1, source.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(st, 2, local_only ? 1 : 0);
        sqlite3_bind_text(st, 3, content.c_str(), -1, SQLITE_TRANSIENT);
        if (!embedding.empty()) {
            sqlite3_bind_blob(st, 4, embedding.data(), static_cast<int>(embedding.size() * sizeof(float)), SQLITE_TRANSIENT);
        } else {
            sqlite3_bind_null(st, 4);
        }
        sqlite3_step(st);
        sqlite3_finalize(st);

        sqlite3_int64 id = sqlite3_last_insert_rowid(db_);
        sqlite3_stmt* fts = nullptr;
        sqlite3_prepare_v2(db_, "INSERT INTO chunks_fts(chunk_id, source, content) VALUES(?,?,?)", -1, &fts, nullptr);
        sqlite3_bind_int64(fts, 1, id);
        sqlite3_bind_text(fts, 2, source.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(fts, 3, content.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_step(fts);
        sqlite3_finalize(fts);
    }

    std::vector<SourceSummary> list_sources() const {
        std::vector<SourceSummary> out;
        const char* sql = "SELECT source, COUNT(*), MAX(local_only) FROM chunks GROUP BY source ORDER BY source;";
        sqlite3_stmt* st = nullptr;
        if (sqlite3_prepare_v2(db_, sql, -1, &st, nullptr) != SQLITE_OK) return out;
        while (sqlite3_step(st) == SQLITE_ROW) {
            SourceSummary s;
            const unsigned char* txt = sqlite3_column_text(st, 0);
            s.source = txt ? reinterpret_cast<const char*>(txt) : "";
            s.chunk_count = sqlite3_column_int(st, 1);
            s.local_only = sqlite3_column_int(st, 2) != 0;
            out.push_back(std::move(s));
        }
        sqlite3_finalize(st);
        return out;
    }

    void delete_source(const std::string& source) {
        sqlite3_stmt* st1 = nullptr;
        if (sqlite3_prepare_v2(db_, "DELETE FROM chunks_fts WHERE chunk_id IN (SELECT id FROM chunks WHERE source = ?);", -1, &st1, nullptr) == SQLITE_OK) {
            sqlite3_bind_text(st1, 1, source.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_step(st1);
            sqlite3_finalize(st1);
        }
        sqlite3_stmt* st2 = nullptr;
        if (sqlite3_prepare_v2(db_, "DELETE FROM chunks WHERE source = ?;", -1, &st2, nullptr) == SQLITE_OK) {
            sqlite3_bind_text(st2, 1, source.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_step(st2);
            sqlite3_finalize(st2);
        }
    }

    std::vector<RetrievedChunk> search(const std::string& query, int top_k,
                                       bool allow_local_only,
                                       const std::vector<float>& query_emb = {}) {
        std::vector<RetrievedChunk> results;
        std::string fts_q = sanitize_fts_query(query);
        if (fts_q.empty()) return results;

        const char* sql = R"SQL(
            SELECT c.id, c.source, c.content, c.local_only, c.embedding, bm25(chunks_fts) AS rank
            FROM chunks_fts f
            JOIN chunks c ON c.id = f.chunk_id
            WHERE chunks_fts MATCH ?
              AND (? = 1 OR c.local_only = 0)
            ORDER BY rank
            LIMIT ?;
        )SQL";

        sqlite3_stmt* st = nullptr;
        if (sqlite3_prepare_v2(db_, sql, -1, &st, nullptr) != SQLITE_OK) return results;
        sqlite3_bind_text(st, 1, fts_q.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(st, 2, allow_local_only ? 1 : 0);
        sqlite3_bind_int(st, 3, top_k * 3);

        while (sqlite3_step(st) == SQLITE_ROW) {
            RetrievedChunk rc;
            rc.id = sqlite3_column_int(st, 0);
            rc.source = reinterpret_cast<const char*>(sqlite3_column_text(st, 1));
            rc.content = reinterpret_cast<const char*>(sqlite3_column_text(st, 2));
            rc.local_only = sqlite3_column_int(st, 3) != 0;
            double bm25_score = -sqlite3_column_double(st, 5);
            rc.score = bm25_score;

            if (!query_emb.empty() && sqlite3_column_type(st, 4) == SQLITE_BLOB) {
                const float* ptr = static_cast<const float*>(sqlite3_column_blob(st, 4));
                size_t n = static_cast<size_t>(sqlite3_column_bytes(st, 4)) / sizeof(float);
                if (n == query_emb.size()) {
                    rc.score = 0.4 * bm25_score + 0.6 * cosine_sim(query_emb, ptr, n);
                }
            }
            results.push_back(std::move(rc));
        }
        sqlite3_finalize(st);

        std::sort(results.begin(), results.end(),
                  [](const auto& a, const auto& b) { return a.score > b.score; });
        if (static_cast<int>(results.size()) > top_k) results.resize(top_k);
        return results;
    }

private:
    sqlite3* db_ = nullptr;
    std::string db_path_;

    static std::string sanitize_fts_query(const std::string& q) {
        std::ostringstream oss;
        std::string token;
        bool first = true;
        for (unsigned char c : q) {
            if (std::isalnum(c)) {
                token.push_back(static_cast<char>(c));
            } else if (!token.empty()) {
                if (token.size() > 1) {
                    if (!first) oss << " OR ";
                    oss << token;
                    first = false;
                }
                token.clear();
            }
        }
        if (token.size() > 1) {
            if (!first) oss << " OR ";
            oss << token;
        }
        return oss.str();
    }

    static double cosine_sim(const std::vector<float>& a, const float* b, size_t n) {
        double dot = 0, na = 0, nb = 0;
        for (size_t i = 0; i < n; ++i) {
            dot += a[i] * b[i]; na += a[i] * a[i]; nb += b[i] * b[i];
        }
        return (na > 0 && nb > 0) ? dot / (std::sqrt(na) * std::sqrt(nb)) : 0.0;
    }
};
