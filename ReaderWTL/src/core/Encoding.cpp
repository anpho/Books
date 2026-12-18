// Encoding.cpp - 文本编码探测：按 BOM/零字节/UTF-8 合法性判定并解码为宽字符串。
#include <cwctype>  // Common.h 用了 std::towlower/iswspace 却只含 <cctype>，此处先补齐
#include "Common.h"

namespace rd {
// Common.h 未声明此函数，按调用方约定在此补声明（实现见下）。
String detectAndDecode(const AString &bytes);
} // namespace rd

namespace rd {
namespace {

// wchar_t 在 Windows 即 UTF-16 单元，按字节序直接组装。
// 注：MultiByteToWideChar 不支持 CP_UTF16/CP_UTF16BE（实测返回 0），故 UTF-16 走手动组装。
static String utf16BytesToWide(const AString &b, bool bigEndian) {
    String w;
    size_t pairs = b.size() / 2;
    w.resize(pairs);
    const unsigned char *p = (const unsigned char *)b.data();
    for (size_t i = 0; i < pairs; ++i) {
        unsigned int lo = bigEndian ? p[2 * i + 1] : p[2 * i];
        unsigned int hi = bigEndian ? p[2 * i]     : p[2 * i + 1];
        w[i] = (wchar_t)(lo | (hi << 8));
    }
    return w;
}

} // namespace

String detectAndDecode(const AString &bytes) {
    const unsigned char *p = (const unsigned char *)bytes.data();
    const size_t n = bytes.size();

    // BOM 判定。
    if (n >= 3 && p[0] == 0xEF && p[1] == 0xBB && p[2] == 0xBF)
        return CodePageToWide(bytes.substr(3), CP_UTF8);              // UTF-8 BOM
    if (n >= 2 && p[0] == 0xFF && p[1] == 0xFE)
        return utf16BytesToWide(bytes.substr(2), false);              // UTF-16LE BOM
    if (n >= 2 && p[0] == 0xFE && p[1] == 0xFF) {
        AString body = bytes.substr(2);
        return utf16BytesToWide(body, true);                          // UTF-16BE BOM
    }

    // 无 BOM：含 0 字节视为 UTF-16，用偶/奇位零字节数量推断字节序。
    bool hasZero = false;
    size_t zeroEven = 0, zeroOdd = 0;
    for (size_t i = 0; i < n; ++i) {
        if (p[i] == 0) { hasZero = true; if (i & 1) ++zeroOdd; else ++zeroEven; }
    }
    if (hasZero)
        return utf16BytesToWide(bytes, zeroOdd >= zeroEven);

    // 无 BOM 且无零字节：严格 UTF-8 优先，失败回退系统 ANSI 代码页。
    int needed = ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                       bytes.data(), (int)n, nullptr, 0);
    if (needed > 0)
        return CodePageToWide(bytes, CP_UTF8);
    return CodePageToWide(bytes, CP_ACP);
}

} // namespace rd
