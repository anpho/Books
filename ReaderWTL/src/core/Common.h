// Common.h - 公共类型与工具（纯 Win32，无跨平台抽象）
#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <string>
#include <vector>
#include <memory>
#include <cstdint>
#include <cstring>
#include <cctype>
#include <cwctype>

namespace rd {

using String  = std::wstring;
using AString = std::string;
using Bytes   = std::vector<BYTE>;

// ---------- 字符串转换：全部走系统 API ----------
inline String Utf8ToWide(const AString &s) {
    if (s.empty()) return String();
    int n = ::MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    String w((size_t)n, L'\0');
    if (n > 0) ::MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}
inline AString WideToUtf8(const String &s) {
    if (s.empty()) return AString();
    int n = ::WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    AString a((size_t)n, '\0');
    if (n > 0) ::WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), &a[0], n, nullptr, nullptr);
    return a;
}
inline String CodePageToWide(const AString &s, UINT cp) {
    if (s.empty()) return String();
    int n = ::MultiByteToWideChar(cp, 0, s.data(), (int)s.size(), nullptr, 0);
    String w((size_t)n, L'\0');
    if (n > 0) ::MultiByteToWideChar(cp, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}
// 按代码页解码，失败(无效字节)时回退到 UTF-8
inline String DecodeBytes(const AString &s, UINT cp) {
    String w = CodePageToWide(s, cp);
    if (w.empty() && !s.empty()) w = Utf8ToWide(s);
    return w;
}

// ---------- 大小写无关比较 / 后缀 ----------
inline AString ToLowerA(AString s) {
    for (char &c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}
inline String ToLowerW(String s) {
    for (wchar_t &c : s) c = (wchar_t)std::towlower((wint_t)c);
    return s;
}
inline bool EndsWithI(const String &s, const wchar_t *suffix) {
    size_t n = wcslen(suffix);
    return s.size() >= n && _wcsicmp(s.c_str() + s.size() - n, suffix) == 0;
}
inline bool StartsWithI(const String &s, const wchar_t *prefix) {
    size_t n = wcslen(prefix);
    return s.size() >= n && _wcsicmp(s.c_str(), prefix) == 0;
}
inline void TrimA(AString &s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace((unsigned char)s[a])) ++a;
    while (b > a && std::isspace((unsigned char)s[b - 1])) --b;
    s = s.substr(a, b - a);
}
inline void TrimW(String &s) {
    size_t a = 0, b = s.size();
    while (a < b && std::iswspace(s[a])) ++a;
    while (b > a && std::iswspace(s[b - 1])) --b;
    s = s.substr(a, b - a);
}

// ---------- 路径工具 ----------
inline String FileNameOf(const String &path) {
    size_t p = path.find_last_of(L"\\/");
    return p == String::npos ? path : path.substr(p + 1);
}
inline String DirNameOf(const String &path) {
    size_t p = path.find_last_of(L"\\/");
    return p == String::npos ? String() : path.substr(0, p);
}
// 去掉扩展名
inline String BaseNameOf(const String &path) {
    String f = FileNameOf(path);
    size_t p = f.find_last_of(L'.');
    return p == String::npos ? f : f.substr(0, p);
}
inline bool FileExists(const String &path) {
    return ::GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

} // namespace rd
