// Settings.cpp - 设置系统实现：以注册表 HKCU\Software\ReaderWTL 持久化全部键值对。
#include <cwctype>  // Common.h 用了 std::towlower/iswspace 却只含 <cctype>，此处先补齐
#include "Settings.h"
#include <cstdlib>
#include <cwchar>

namespace rd {
namespace {

const wchar_t *kRegistryRoot = L"Software\\ReaderWTL";

// 用 kSettings 表填充默认值。
void fillDefaults(std::map<String, String> &m) {
    for (const SettingDef &d : kSettings)
        m[d.key] = d.def ? d.def : L"";
}

// 动态键（调用方自建）查不到定义，按字符串写。
const SettingDef *findDef(const wchar_t *key) {
    for (const SettingDef &d : kSettings) {
        if (std::wcscmp(d.key, key) == 0) return &d;
    }
    return nullptr;
}

} // namespace

const wchar_t *Settings::kRoot = kRegistryRoot;

Settings::Settings() {
    fillDefaults(m_values);
}

Settings &Settings::instance() {
    static Settings s;
    return s;
}

void Settings::load() {
    fillDefaults(m_values);                 // 先填默认值，再用已存值覆盖

    HKEY hKey = nullptr;
    if (::RegOpenKeyExW(HKEY_CURRENT_USER, kRoot, 0, KEY_READ, &hKey) != ERROR_SUCCESS)
        return;

    DWORD index = 0;
    wchar_t name[512];
    for (;;) {
        DWORD nameLen = 512;
        DWORD type = 0, size = 0;
        LRESULT r = ::RegEnumValueW(hKey, index++, name, &nameLen,
                                    nullptr, &type, nullptr, &size);
        if (r != ERROR_SUCCESS) break;

        if (type == REG_DWORD && size >= sizeof(DWORD)) {
            DWORD v = 0, sz = sizeof(v);
            if (::RegQueryValueExW(hKey, name, nullptr, &type,
                                   reinterpret_cast<BYTE *>(&v), &sz) == ERROR_SUCCESS) {
                wchar_t buf[32];
                std::swprintf(buf, 32, L"%lu", (unsigned long)v);
                m_values[name] = buf;
            }
        } else if (type == REG_SZ && size >= sizeof(wchar_t)) {
            std::vector<wchar_t> buf(size / sizeof(wchar_t) + 1, 0);
            DWORD sz = size;
            if (::RegQueryValueExW(hKey, name, nullptr, &type,
                                   reinterpret_cast<BYTE *>(&buf[0]), &sz) == ERROR_SUCCESS) {
                m_values[name] = buf.data();
            }
        }
    }
    ::RegCloseKey(hKey);
}

void Settings::save() {
    HKEY hKey = nullptr;
    if (::RegCreateKeyExW(HKEY_CURRENT_USER, kRoot, 0, nullptr, REG_OPTION_NON_VOLATILE,
                          KEY_WRITE, nullptr, &hKey, nullptr) != ERROR_SUCCESS)
        return;

    for (const auto &kv : m_values) {
        const SettingDef *def = findDef(kv.first.c_str());
        if (def && def->type == 3) {          // color：REG_DWORD，原样 0x00BBGGRR
            DWORD v = (DWORD)std::wcstoul(kv.second.c_str(), nullptr, 10);
            ::RegSetValueExW(hKey, kv.first.c_str(), 0, REG_DWORD,
                             reinterpret_cast<const BYTE *>(&v), sizeof(v));
        } else {
            ::RegSetValueExW(hKey, kv.first.c_str(), 0, REG_SZ,
                             reinterpret_cast<const BYTE *>(kv.second.c_str()),
                             (DWORD)((kv.second.size() + 1) * sizeof(wchar_t)));
        }
    }
    ::RegCloseKey(hKey);
}

String Settings::getString(const wchar_t *key) const {
    auto it = m_values.find(key);
    return it == m_values.end() ? String() : it->second;
}

bool Settings::getBool(const wchar_t *key) const {
    String s = getString(key);
    if (s.empty()) return false;
    String low = ToLowerW(s);
    if (low == L"true" || low == L"yes" || low == L"on") return true;
    return std::wcstol(s.c_str(), nullptr, 10) != 0;
}

int Settings::getInt(const wchar_t *key) const {
    return (int)std::wcstol(getString(key).c_str(), nullptr, 10);
}

double Settings::getDouble(const wchar_t *key) const {
    return _wtof(getString(key).c_str());
}

COLORREF Settings::getColor(const wchar_t *key) const {
    return (COLORREF)std::wcstoul(getString(key).c_str(), nullptr, 10);
}

void Settings::setBool(const wchar_t *key, bool v) {
    m_values[key] = v ? L"1" : L"0";
}

void Settings::setInt(const wchar_t *key, int v) {
    wchar_t buf[32];
    std::swprintf(buf, 32, L"%d", v);
    m_values[key] = buf;
}

void Settings::setDouble(const wchar_t *key, double v) {
    wchar_t buf[64];
    std::swprintf(buf, 64, L"%.10g", v);
    m_values[key] = buf;
}

void Settings::setString(const wchar_t *key, const String &v) {
    m_values[key] = v;
}

void Settings::setColor(const wchar_t *key, COLORREF v) {
    wchar_t buf[32];
    std::swprintf(buf, 32, L"%lu", (unsigned long)v);
    m_values[key] = buf;
}

} // namespace rd
