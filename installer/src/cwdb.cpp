#include "cwdb.h"
#include "util.h"
#include "sqlite3.h"

namespace cwdb {

static const uint32_t kKey[44] = {
    4242, 9551, 840, 84800, 9242, 9846, 127, 9, 9483, 394, 123, 4834, 32444,
    24355, 2433, 17, 34234, 42342, 4243, 14, 184934, 1987, 3094, 1901, 89409,
    4813, 37, 143, 3490, 19483, 1343, 432, 84732, 9184, 9612, 1233, 3434, 1839,
    2984, 1993, 2984, 4895, 816583, 13,
};

std::vector<uint8_t> Decode(const std::vector<uint8_t>& in) {
    std::vector<uint8_t> d(in.size());
    for (size_t i = 0; i < in.size(); ++i) d[i] = (uint8_t)~in[i];
    size_t n = d.size();
    for (size_t i = n; i-- > 0;) {
        size_t j = (i + kKey[i % 44]) % n;
        std::swap(d[i], d[j]);
    }
    return d;
}

std::vector<uint8_t> Encode(const std::vector<uint8_t>& in) {
    std::vector<uint8_t> d(in.size());
    for (size_t i = 0; i < in.size(); ++i) d[i] = (uint8_t)~in[i];
    size_t n = d.size();
    for (size_t i = 0; i < n; ++i) {
        size_t j = (i + kKey[i % 44]) % n;
        std::swap(d[i], d[j]);
    }
    return d;
}

Database::~Database() { Close(); }

bool Database::Open(const std::wstring& path, bool writable) {
    Close();
    int flags = writable ? SQLITE_OPEN_READWRITE : SQLITE_OPEN_READONLY;
    int rc = sqlite3_open_v2(util::ToUtf8(path).c_str(), &db_, flags, nullptr);
    if (rc != SQLITE_OK) {
        error_ = db_ ? sqlite3_errmsg(db_) : "sqlite3_open_v2 failed";
        Close();
        return false;
    }
    return true;
}

void Database::Close() {
    if (db_) sqlite3_close(db_);
    db_ = nullptr;
}

bool Database::Get(const std::string& key, std::vector<uint8_t>& out) {
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db_, "SELECT value FROM blobs WHERE key = ?", -1, &st, nullptr) != SQLITE_OK) {
        error_ = sqlite3_errmsg(db_);
        return false;
    }
    sqlite3_bind_text(st, 1, key.c_str(), -1, SQLITE_TRANSIENT);
    bool found = false;
    if (sqlite3_step(st) == SQLITE_ROW) {
        auto p = (const uint8_t*)sqlite3_column_blob(st, 0);
        int n = sqlite3_column_bytes(st, 0);
        out = Decode(std::vector<uint8_t>(p, p + n));
        found = true;
    }
    sqlite3_finalize(st);
    return found;
}

bool Database::Put(const std::string& key, const std::vector<uint8_t>& plain) {
    std::vector<uint8_t> enc = Encode(plain);
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db_, "INSERT OR REPLACE INTO blobs(key, value) VALUES(?, ?)", -1, &st, nullptr) != SQLITE_OK) {
        error_ = sqlite3_errmsg(db_);
        return false;
    }
    sqlite3_bind_text(st, 1, key.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_blob(st, 2, enc.data(), (int)enc.size(), SQLITE_TRANSIENT);
    bool ok = sqlite3_step(st) == SQLITE_DONE;
    if (!ok) error_ = sqlite3_errmsg(db_);
    sqlite3_finalize(st);
    return ok;
}

std::vector<std::string> Database::Keys() {
    std::vector<std::string> keys;
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db_, "SELECT key FROM blobs ORDER BY key", -1, &st, nullptr) != SQLITE_OK) return keys;
    while (sqlite3_step(st) == SQLITE_ROW) keys.emplace_back((const char*)sqlite3_column_text(st, 0));
    sqlite3_finalize(st);
    return keys;
}

bool Database::Begin() { return sqlite3_exec(db_, "BEGIN", nullptr, nullptr, nullptr) == SQLITE_OK; }
bool Database::Commit() { return sqlite3_exec(db_, "COMMIT", nullptr, nullptr, nullptr) == SQLITE_OK; }

} // namespace cwdb
