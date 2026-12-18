// Archive.cpp - ZIP 容器实现：open 只解析中央目录，成员按需流式解压并做 LRU 缓存。

#include "Archive.h"

#include <zlib.h>

#include <algorithm>
#include <cstring>
#include <list>
#include <map>
#include <string>
#include <vector>

namespace rd {
namespace {

const DWORD kLocalSig    = 0x04034b50;
const DWORD kCentralSig  = 0x02014b50;
const DWORD kEocdSig     = 0x06054b50;
const size_t kNoLimit    = (size_t)-1;
const size_t kCacheMax   = 8;

unsigned rd16(const char *p) {
    return (unsigned)(unsigned char)p[0] | ((unsigned)(unsigned char)p[1] << 8);
}
DWORD rd32(const char *p) {
    return (DWORD)(unsigned char)p[0]
         | ((DWORD)(unsigned char)p[1] << 8)
         | ((DWORD)(unsigned char)p[2] << 16)
         | ((DWORD)(unsigned char)p[3] << 24);
}

struct Entry {
    WORD      method = 0;
    DWORD     compSize = 0;
    DWORD     uncompSize = 0;
    ULONGLONG localOffset = 0;
};

class ZipArchive : public Archive {
public:
    ZipArchive() : m_file(INVALID_HANDLE_VALUE), m_size(0), m_good(false) {}
    ~ZipArchive() {
        if (m_file != INVALID_HANDLE_VALUE) ::CloseHandle(m_file);
    }

    bool open(const String &path) override;
    bool has(const AString &name) const override {
        return m_good && m_entries.find(name) != m_entries.end();
    }
    bool readEntry(const AString &name, AString &out) override;
    bool readEntryPrefix(const AString &name, size_t maxBytes, AString &out) override;
    const std::vector<AString> &names() const override { return m_names; }
    bool findBySuffix(const AString &suffix, AString &out) const override;

private:
    bool readRaw(ULONGLONG off, DWORD size, void *dst);
    bool inflateEntry(const Entry &e, size_t limit, AString &out);
    static AString normalizeName(const AString &raw, bool utf8Flag);
    void touch(const AString &name);

    HANDLE                    m_file;
    ULONGLONG                 m_size;
    bool                      m_good;
    std::map<AString, Entry>  m_entries;
    std::vector<AString>      m_names;
    std::map<AString, AString> m_cache;
    std::list<AString>        m_lru;
};

// 把 ZIP 成员名统一规范成 UTF-8 字节串；bit11 已为 UTF-8，否则按 CP437 解码。
AString ZipArchive::normalizeName(const AString &raw, bool utf8Flag) {
    if (utf8Flag) return raw;
    return WideToUtf8(DecodeBytes(raw, 437));
}

bool ZipArchive::readRaw(ULONGLONG off, DWORD size, void *dst) {
    if (m_file == INVALID_HANDLE_VALUE || size == 0) return true;
    if (off > m_size || (ULONGLONG)size > m_size - off) return false;
    LARGE_INTEGER li;
    li.QuadPart = (LONGLONG)off;
    if (!::SetFilePointerEx(m_file, li, nullptr, FILE_BEGIN)) return false;
    DWORD done = 0;
    while (done < size) {
        DWORD got = 0;
        BYTE *p = static_cast<BYTE *>(dst) + done;
        if (!::ReadFile(m_file, p, size - done, &got, nullptr) || got == 0) return false;
        done += got;
    }
    return true;
}

// 只解析中央目录，完全不触碰成员内容。
bool ZipArchive::open(const String &path) {
    m_good = false;
    m_entries.clear();
    m_names.clear();
    m_cache.clear();
    m_lru.clear();
    if (m_file != INVALID_HANDLE_VALUE) {
        ::CloseHandle(m_file);
        m_file = INVALID_HANDLE_VALUE;
    }

    m_file = ::CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (m_file == INVALID_HANDLE_VALUE) return false;

    LARGE_INTEGER li;
    if (!::GetFileSizeEx(m_file, &li) || li.QuadPart < 22) return false;
    m_size = (ULONGLONG)li.QuadPart;

    const size_t tailMax = 22 + 65535;
    const size_t tail = (size_t)std::min<ULONGLONG>(m_size, tailMax);
    std::vector<char> buf(tail);
    if (!readRaw(m_size - tail, (DWORD)tail, buf.data())) return false;

    size_t eocd = std::string::npos;
    for (size_t i = tail - 22; ; --i) {
        if (rd32(&buf[i]) == kEocdSig) {
            unsigned commentLen = rd16(&buf[i + 20]);
            if (i + 22 + commentLen <= tail) { eocd = i; break; }
        }
        if (i == 0) break;
    }
    if (eocd == std::string::npos) return false;

    unsigned total = rd16(&buf[eocd + 10]);
    DWORD cdSize = rd32(&buf[eocd + 12]);
    DWORD cdOff  = rd32(&buf[eocd + 16]);
    if (cdOff > m_size || cdSize > m_size - cdOff) return false;

    std::vector<char> cd(cdSize);
    if (cdSize && !readRaw(cdOff, cdSize, cd.data())) return false;

    size_t p = 0;
    for (unsigned i = 0; i < total; ++i) {
        if (p + 46 > cd.size() || rd32(&cd[p]) != kCentralSig) return false;
        unsigned flags   = rd16(&cd[p + 8]);
        WORD     method  = (WORD)rd16(&cd[p + 10]);
        DWORD    comp    = rd32(&cd[p + 20]);
        DWORD    uncomp  = rd32(&cd[p + 24]);
        unsigned fnLen   = rd16(&cd[p + 28]);
        unsigned exLen   = rd16(&cd[p + 30]);
        unsigned cmLen   = rd16(&cd[p + 32]);
        DWORD    localOff = rd32(&cd[p + 42]);
        size_t need = 46 + (size_t)fnLen + exLen + cmLen;
        if (p + need > cd.size()) return false;

        AString raw(&cd[p + 46], fnLen);
        AString name = normalizeName(raw, (flags & 0x800u) != 0);
        if (!name.empty() && m_entries.find(name) == m_entries.end()) {
            Entry e;
            e.method = method;
            e.compSize = comp;
            e.uncompSize = uncomp;
            e.localOffset = localOff;
            m_entries[name] = e;
            m_names.push_back(name);
        }
        p += need;
    }

    m_good = true;
    return true;
}

// method 0 直接读；method 8 用 raw inflate（负 MAX_WBITS）流式解压。
// limit == kNoLimit 表示读全量，否则最多产出 limit 字节。
bool ZipArchive::inflateEntry(const Entry &e, size_t limit, AString &out) {
    char lh[30];
    if (!readRaw(e.localOffset, 30, lh) || rd32(lh) != kLocalSig) return false;
    unsigned fnLen = rd16(lh + 26);
    unsigned exLen = rd16(lh + 28);
    ULONGLONG dataOff = e.localOffset + 30 + fnLen + exLen;

    if (e.method == 0) {
        DWORD n = e.uncompSize;
        if (limit != kNoLimit && n > limit) n = (DWORD)limit;
        if (n > m_size - dataOff) return false;
        AString result(n, '\0');
        if (n && !readRaw(dataOff, n, &result[0])) return false;
        out = result;
        return true;
    }
    if (e.method != 8) return false;

    z_stream zs;
    std::memset(&zs, 0, sizeof(zs));
    if (::inflateInit2(&zs, -MAX_WBITS) != Z_OK) return false;

    const size_t kIn = 2048, kOut = 32768;
    std::vector<BYTE> in(kIn), tmp(kOut);
    ULONGLONG pos = dataOff;
    DWORD remaining = e.compSize;
    AString result;
    bool ok = true;

    for (;;) {
        if (limit != kNoLimit && result.size() >= limit) break;
        if (zs.avail_in == 0) {
            if (remaining == 0) break;
            DWORD want = (DWORD)std::min(kIn, (size_t)remaining);
            if (!readRaw(pos, want, in.data())) { ok = false; break; }
            pos += want;
            remaining -= want;
            zs.next_in = in.data();
            zs.avail_in = (uInt)want;
        }
        zs.next_out = tmp.data();
        zs.avail_out = (uInt)kOut;
        int ret = ::inflate(&zs, Z_NO_FLUSH);
        size_t produced = kOut - zs.avail_out;
        if (limit != kNoLimit && produced > limit - result.size())
            produced = limit - result.size();
        if (produced) result.append((const char *)tmp.data(), produced);
        if (ret == Z_STREAM_END) break;
        if (ret != Z_OK) {
            if (ret == Z_BUF_ERROR && zs.avail_in == 0 && remaining == 0) break;
            ok = false;
            break;
        }
        if (produced == 0 && zs.avail_in == 0 && remaining == 0) break;
    }
    ::inflateEnd(&zs);
    if (!ok) return false;
    if (limit != kNoLimit && result.size() > limit) result.resize(limit);
    out = result;
    return true;
}

void ZipArchive::touch(const AString &name) {
    m_lru.remove(name);
    m_lru.push_front(name);
}

bool ZipArchive::readEntry(const AString &name, AString &out) {
    if (!m_good) return false;
    std::map<AString, AString>::iterator hit = m_cache.find(name);
    if (hit != m_cache.end()) {
        touch(name);
        out = hit->second;
        return true;
    }
    std::map<AString, Entry>::iterator it = m_entries.find(name);
    if (it == m_entries.end()) return false;
    AString data;
    if (!inflateEntry(it->second, kNoLimit, data)) return false;
    touch(name);
    m_cache[name] = data;
    while (m_lru.size() > kCacheMax) {
        m_cache.erase(m_lru.back());
        m_lru.pop_back();
    }
    out = data;
    return true;
}

bool ZipArchive::readEntryPrefix(const AString &name, size_t maxBytes, AString &out) {
    if (!m_good) return false;
    out.clear();
    std::map<AString, AString>::iterator hit = m_cache.find(name);
    if (hit != m_cache.end()) {
        touch(name);
        out = hit->second.substr(0, maxBytes);
        return true;
    }
    std::map<AString, Entry>::iterator it = m_entries.find(name);
    if (it == m_entries.end()) return false;
    AString data;
    if (!inflateEntry(it->second, maxBytes, data)) return false;
    out = data;
    return true;
}

bool ZipArchive::findBySuffix(const AString &suffix, AString &out) const {
    AString s = ToLowerA(suffix);
    for (size_t i = 0; i < m_names.size(); ++i) {
        AString n = ToLowerA(m_names[i]);
        if (n.size() >= s.size() && n.compare(n.size() - s.size(), s.size(), s) == 0) {
            out = m_names[i];
            return true;
        }
    }
    return false;
}

} // namespace

Archive *openArchive(const String &path) {
    HANDLE h = ::CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ,
                             nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return nullptr;
    char magic[4] = {0, 0, 0, 0};
    DWORD got = 0;
    BOOL ok = ::ReadFile(h, magic, 4, &got, nullptr);
    ::CloseHandle(h);
    if (!ok || got != 4 || magic[0] != 'P' || magic[1] != 'K' ||
        magic[2] != '\x03' || magic[3] != '\x04') {
        return nullptr;
    }

    ZipArchive *z = new ZipArchive();
    if (!z->open(path)) {
        delete z;
        return nullptr;
    }
    return z;
}

} // namespace rd
