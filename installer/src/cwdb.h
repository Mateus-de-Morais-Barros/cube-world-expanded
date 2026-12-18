// Cube World Expanded - access to the game's asset databases (data1.db .. data4.db)
//
// Each file is a SQLite database with one table: blobs(key TEXT PRIMARY KEY, value BLOB).
// Every blob is obfuscated: all bytes are inverted and then shuffled by a series of
// swaps driven by a fixed 44-number key. The format was documented by DRayX for the
// cuwo project (github.com/matpow2/cuwo); this is an independent implementation.
#pragma once
#include <string>
#include <vector>
#include <cstdint>

struct sqlite3;

namespace cwdb {

std::vector<uint8_t> Decode(const std::vector<uint8_t>& data);
std::vector<uint8_t> Encode(const std::vector<uint8_t>& data);

class Database {
public:
    Database() = default;
    ~Database();
    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    bool Open(const std::wstring& path, bool writable);
    void Close();
    // Reads and decodes one entry. Returns false if the key does not exist.
    bool Get(const std::string& key, std::vector<uint8_t>& out);
    // Encodes and inserts or replaces one entry.
    bool Put(const std::string& key, const std::vector<uint8_t>& plain);
    std::vector<std::string> Keys();
    bool Begin();
    bool Commit();
    std::string LastError() const { return error_; }

private:
    ::sqlite3* db_ = nullptr;
    std::string error_;
};

} // namespace cwdb
