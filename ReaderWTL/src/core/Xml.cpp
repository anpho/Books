// Xml.cpp - 手写紧凑 XML SAX 解析器：UTF-8/UTF-16 归一化、元素/属性/文本/CDATA/实体回调。
#include <cwctype>  // Common.h 用了 std::towlower/iswspace 却只含 <cctype>，此处先补齐
#include "Xml.h"

namespace rd {
namespace {

// ---------- UTF-16 字节 → 宽字符串（手动按字节序组装，避免依赖 CP_UTF16 转换限制） ----------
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

// 把任意受支持编码的字节流归一化为 UTF-8，供后续按字节解析。
static AString normalizeXmlInput(const AString &bytes) {
    const unsigned char *p = (const unsigned char *)bytes.data();
    const size_t n = bytes.size();

    if (n >= 3 && p[0] == 0xEF && p[1] == 0xBB && p[2] == 0xBF)
        return bytes.substr(3);                       // UTF-8 BOM
    if (n >= 2 && p[0] == 0xFF && p[1] == 0xFE)
        return WideToUtf8(utf16BytesToWide(bytes.substr(2), false)); // UTF-16LE BOM
    if (n >= 2 && p[0] == 0xFE && p[1] == 0xFF)
        return WideToUtf8(utf16BytesToWide(bytes.substr(2), true));  // UTF-16BE BOM

    // 无 BOM：含 0 字节按 UTF-16 处理，用偶/奇位零字节数量推断字节序。
    size_t zeroEven = 0, zeroOdd = 0;
    bool hasZero = false;
    for (size_t i = 0; i < n; ++i) {
        if (p[i] == 0) { hasZero = true; if (i & 1) ++zeroOdd; else ++zeroEven; }
    }
    if (hasZero)
        return WideToUtf8(utf16BytesToWide(bytes, zeroOdd >= zeroEven ? false : true));

    return bytes;                                     // 无 BOM UTF-8
}

// ---------- 实体与工具 ----------
static void appendUtf8(AString &out, unsigned int cp) {
    if (cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) { out.push_back('?'); return; }
    if (cp <= 0x7F) {
        out.push_back((char)cp);
    } else if (cp <= 0x7FF) {
        out.push_back((char)(0xC0 | (cp >> 6)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back((char)(0xE0 | (cp >> 12)));
        out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    } else {
        out.push_back((char)(0xF0 | (cp >> 18)));
        out.push_back((char)(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    }
}

// 解码 amp/lt/gt/quot/apos 与 &#NNN; / &#xHHH;。
// 数字实体非法 → 返回 false（畸形输入）；未知命名实体按字面保留（对真实 ebook 更宽容）。
static bool decodeEntities(const AString &in, AString &out) {
    out.clear();
    out.reserve(in.size());
    const size_t n = in.size();
    size_t i = 0;
    while (i < n) {
        if (in[i] != '&') { out.push_back(in[i]); ++i; continue; }
        size_t semi = in.find(';', i + 1);
        if (semi == AString::npos || semi - i > 32) { out.push_back('&'); ++i; continue; }
        AString name = in.substr(i + 1, semi - i - 1);
        if      (name == "amp")  out.push_back('&');
        else if (name == "lt")   out.push_back('<');
        else if (name == "gt")   out.push_back('>');
        else if (name == "quot") out.push_back('"');
        else if (name == "apos") out.push_back('\'');
        else if (name.size() > 1 && name[0] == '#') {
            int base = 10;
            size_t k = 1;
            if (name.size() > 2 && (name[1] == 'x' || name[1] == 'X')) { base = 16; k = 2; }
            if (k >= name.size()) return false;
            unsigned int cp = 0;
            bool ok = true;
            for (; k < name.size(); ++k) {
                char c = name[k];
                int d = -1;
                if      (c >= '0' && c <= '9') d = c - '0';
                else if (base == 16 && c >= 'a' && c <= 'f') d = c - 'a' + 10;
                else if (base == 16 && c >= 'A' && c <= 'F') d = c - 'A' + 10;
                else { ok = false; break; }
                cp = cp * (unsigned int)base + (unsigned int)d;
                if (cp > 0x10FFFF) { ok = false; break; }
            }
            if (!ok) return false;
            appendUtf8(out, cp);
        } else {
            out.append(in, i, semi - i + 1);          // 未知实体：原样保留
        }
        i = semi + 1;
    }
    return true;
}

static bool isNameStart(unsigned char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' || c == ':' || c >= 0x80;
}
static bool isNameChar(unsigned char c) {
    return isNameStart(c) || (c >= '0' && c <= '9') || c == '-' || c == '.';
}

// ---------- 解析器 ----------
struct Parser {
    const AString &s;
    size_t p;
    XmlHandler &h;
    AString *err;

    Parser(const AString &text, XmlHandler &handler, AString *error)
        : s(text), p(0), h(handler), err(error) {}

    bool fail(const AString &msg) { if (err) *err = msg; return false; }
    bool eof() const { return p >= s.size(); }
    void skipWs() { while (p < s.size() && (unsigned char)s[p] <= 0x20) ++p; }
    bool startsWith(const char *lit) const {
        size_t n = std::strlen(lit);
        return p + n <= s.size() && std::memcmp(s.data() + p, lit, n) == 0;
    }
    bool expect(char c) { if (p < s.size() && s[p] == c) { ++p; return true; } return false; }

    bool parseName(AString &name) {
        if (p >= s.size() || !isNameStart((unsigned char)s[p])) return fail("invalid name");
        size_t start = p++;
        while (p < s.size() && isNameChar((unsigned char)s[p])) ++p;
        name = s.substr(start, p - start);
        return true;
    }

    // 跳过注释 / PI / DOCTYPE（含 [...] 内部子集）；返回 false 表示不是声明。
    bool skipMarkup() {
        if (startsWith("<!--")) {
            size_t e = s.find("-->", p + 4);
            if (e == AString::npos) return fail("unterminated comment");
            p = e + 3; return true;
        }
        if (startsWith("<?")) {
            size_t e = s.find("?>", p + 2);
            if (e == AString::npos) return fail("unterminated processing instruction");
            p = e + 2; return true;
        }
        if (startsWith("<!")) {
            size_t i = p + 2;
            int depth = 0;
            for (; i < s.size(); ++i) {
                char c = s[i];
                if      (c == '[') ++depth;
                else if (c == ']') --depth;
                else if (c == '>' && depth <= 0) { p = i + 1; return true; }
            }
            return fail("unterminated declaration");
        }
        return false;
    }

    bool parseCData() {
        size_t start = p + 9;                         // 跳过 "<![CDATA["
        size_t e = s.find("]]>", start);
        if (e == AString::npos) return fail("unterminated CDATA");
        h.characters(s.substr(start, e - start));     // 原样回调
        p = e + 3;
        return true;
    }

    bool parseText() {
        size_t start = p;
        while (p < s.size() && s[p] != '<') ++p;
        AString dec;
        if (!decodeEntities(s.substr(start, p - start), dec)) return false;
        if (!dec.empty()) h.characters(dec);
        return true;
    }

    bool parseElement() {
        ++p;                                          // '<'
        AString tag;
        if (!parseName(tag)) return false;
        std::map<AString, AString> attrs;

        for (;;) {
            skipWs();
            if (eof()) return fail("unterminated start tag");
            if (startsWith("/>")) {                   // 自闭合
                p += 2;
                h.startElement(tag, attrs);
                h.endElement(tag);
                return true;
            }
            if (s[p] == '>') { ++p; break; }

            AString aname;
            if (!parseName(aname)) return fail("invalid attribute name");
            skipWs();
            if (!expect('=')) return fail("expected '=' in attribute");
            skipWs();
            if (eof() || (s[p] != '"' && s[p] != '\'')) return fail("expected attribute quote");
            char q = s[p++];
            size_t vs = p;
            while (p < s.size() && s[p] != q) ++p;
            if (eof()) return fail("unterminated attribute value");
            AString raw = s.substr(vs, p - vs);
            ++p;
            AString val;
            if (!decodeEntities(raw, val)) return false;
            attrs[aname] = val;
        }

        h.startElement(tag, attrs);

        for (;;) {
            if (eof()) return fail("missing end tag: " + tag);
            if (s[p] == '<') {
                if      (startsWith("<![CDATA[")) { if (!parseCData()) return false; }
                else if (startsWith("</")) {
                    p += 2;
                    AString endName;
                    if (!parseName(endName)) return false;
                    skipWs();
                    if (!expect('>')) return fail("expected '>' in end tag");
                    if (endName != tag) return fail("mismatched end tag: " + endName);
                    h.endElement(tag);
                    return true;
                } else if (startsWith("<!--") || startsWith("<?") || startsWith("<!")) {
                    if (!skipMarkup()) return false;
                } else {
                    if (!parseElement()) return false;
                }
            } else {
                if (!parseText()) return false;
            }
        }
    }

    bool parseDocument() {
        for (;;) {
            skipWs();
            if (eof()) return true;
            if (s[p] == '<') {
                if      (startsWith("<![CDATA[")) { if (!parseCData()) return false; }
                else if (startsWith("</")) return fail("unexpected end tag");
                else if (startsWith("<!--") || startsWith("<?") || startsWith("<!")) {
                    if (!skipMarkup()) return false;
                } else {
                    if (!parseElement()) return false;
                }
            } else {
                if (!parseText()) return false;
            }
        }
    }
};

} // namespace

bool parseXml(const AString &bytes, XmlHandler &handler, AString *error) {
    if (error) error->clear();
    AString utf8 = normalizeXmlInput(bytes);
    Parser parser(utf8, handler, error);
    return parser.parseDocument();
}

} // namespace rd
