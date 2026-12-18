#pragma once
#include <string>
#include <vector>
#include <cstdint>

namespace util {

std::string ToUtf8(const std::wstring& w);
std::wstring FromUtf8(const std::string& s);

bool FileExists(const std::wstring& path);
bool DirExists(const std::wstring& path);
bool MakeDirs(const std::wstring& path);            // like mkdir -p
bool ReadFile(const std::wstring& path, std::vector<uint8_t>& out);
bool WriteFile(const std::wstring& path, const std::vector<uint8_t>& data);
bool CopyFileTo(const std::wstring& from, const std::wstring& to, bool overwrite);
uint64_t FileSize(const std::wstring& path);
std::wstring Md5File(const std::wstring& path);     // lowercase hex, empty on error

struct Entry { std::wstring rel; bool dir; };
// Lists every file and folder under `root`, with paths relative to it.
std::vector<Entry> ListTree(const std::wstring& root);
std::vector<std::wstring> ListDir(const std::wstring& dir, bool dirs);

std::wstring Join(const std::wstring& a, const std::wstring& b);
std::wstring Parent(const std::wstring& path);
std::wstring ExeDir();
std::wstring KnownFolder(int csidl);

// Runs a program and waits; returns its exit code or -1.
int Run(const std::wstring& cmdline, const std::wstring& cwd = L"");

bool CreateShortcut(const std::wstring& lnk, const std::wstring& target, const std::wstring& workdir, const std::wstring& desc);

} // namespace util
