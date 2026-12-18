// FormatCommon.h - 纯文本类格式插件的共享小工具（内部头文件，不对外暴露）
#pragma once
#include "../core/Common.h"
#include <cstdio>
#include <cwctype>
#include <algorithm>

// core-impl 提供编码探测；若其新增了 Encoding.h 则优先使用声明
#if defined(__has_include)
#  if __has_include("../core/Encoding.h")
#    include "../core/Encoding.h"
#    define RD_FORMAT_HAS_ENCODING_HEADER 1
#  endif
#endif
#ifndef RD_FORMAT_HAS_ENCODING_HEADER
namespace rd {
// 签名由架构约定：core/Encoding.cpp 实现
String detectAndDecode(const AString &bytes);
}
#endif

namespace rd {
namespace fmt {

// 读取文件全部字节
inline bool readFileBytes(const String &path, AString &out) {
    FILE *f = nullptr;
    if (::_wfopen_s(&f, path.c_str(), L"rb") != 0 || !f) return false;
    if (::fseek(f, 0, SEEK_END) != 0) { ::fclose(f); return false; }
    long n = ::ftell(f);
    if (n < 0) { ::fclose(f); return false; }
    ::rewind(f);
    out.assign((size_t)n, '\0');
    size_t got = n > 0 ? ::fread(&out[0], 1, (size_t)n, f) : 0;
    ::fclose(f);
    out.resize(got);
    return true;
}

// 向段落追加文本；相邻同样式片段合并
inline void addText(Paragraph &p, const String &text,
                    SpanKind kind = SpanKind::Regular, const String &href = String()) {
    if (text.empty()) return;
    if (!p.spans.empty() && p.spans.back().kind == kind &&
        p.spans.back().href == href) {
        p.spans.back().text += text;
        return;
    }
    Span s;
    s.kind = kind;
    s.text = text;
    s.href = href;
    p.spans.push_back(s);
}

// 结束当前段落并入 book；丢弃全空白段落
inline void endPara(Book &book, Paragraph &p) {
    if (!p.spans.empty()) {
        bool any = false;
        for (Span &s : p.spans) {
            while (!s.text.empty() &&
                   (s.text.back() == L'\n' || s.text.back() == L'\r' ||
                    s.text.back() == L' ' || s.text.back() == L'\t'))
                s.text.pop_back();
            if (!s.text.empty()) any = true;
        }
        if (any) book.paragraphs.push_back(p);
    }
    p = Paragraph();
}

// 按行切分（去掉 \r）；保留空行
inline std::vector<String> splitLines(const String &text) {
    std::vector<String> lines;
    String cur;
    for (wchar_t c : text) {
        if (c == L'\n') { lines.push_back(cur); cur.clear(); }
        else if (c != L'\r') cur.push_back(c);
    }
    if (!cur.empty()) lines.push_back(cur);
    return lines;
}

// 折叠 HTML 空白（保留换行）
inline String collapseSpace(const String &s) {
    String out;
    out.reserve(s.size());
    bool pending = false;
    for (wchar_t c : s) {
        if (c == L'\n') { if (pending) { out.push_back(L' '); pending = false; } out.push_back(c); }
        else if (c == L'\r') { /* ignore */ }
        else if (std::iswspace(c)) pending = true;
        else { if (pending) { out.push_back(L' '); pending = false; } out.push_back(c); }
    }
    if (pending) out.push_back(L' ');
    return out;
}

// 解析 HTML 实体
inline String decodeEntities(const String &s) {
    String out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        if (s[i] != L'&') { out.push_back(s[i++]); continue; }
        size_t semi = s.find(L';', i + 1);
        if (semi == String::npos || semi - i > 12) { out.push_back(s[i++]); continue; }
        String e = s.substr(i + 1, semi - i - 1);
        wchar_t ch = 0;
        bool ok = true;
        if (e == L"amp") ch = L'&';
        else if (e == L"lt") ch = L'<';
        else if (e == L"gt") ch = L'>';
        else if (e == L"quot") ch = L'"';
        else if (e == L"apos") ch = L'\'';
        else if (e == L"nbsp") ch = L'\u00A0';
        else if (e.size() > 2 && e[0] == L'#' && (e[1] == L'x' || e[1] == L'X')) {
            unsigned v = 0;
            for (size_t k = 2; k < e.size(); ++k) {
                wchar_t c = e[k];
                unsigned d;
                if (c >= L'0' && c <= L'9') d = (unsigned)(c - L'0');
                else if (c >= L'a' && c <= L'f') d = (unsigned)(c - L'a' + 10);
                else if (c >= L'A' && c <= L'F') d = (unsigned)(c - L'A' + 10);
                else { ok = false; break; }
                v = v * 16 + d;
            }
            ch = (wchar_t)v;
        } else if (e.size() > 1 && e[0] == L'#') {
            unsigned v = 0;
            for (size_t k = 1; k < e.size(); ++k) {
                if (e[k] < L'0' || e[k] > L'9') { ok = false; break; }
                v = v * 10 + (unsigned)(e[k] - L'0');
            }
            ch = (wchar_t)v;
        } else ok = false;
        if (ok) { out.push_back(ch); i = semi + 1; }
        else { out.push_back(s[i++]); }
    }
    return out;
}

// 取属性值（大小写无关，单/双引号）
inline String attrValue(const String &attrs, const wchar_t *key) {
    size_t i = 0;
    while (i < attrs.size()) {
        while (i < attrs.size() && std::iswspace(attrs[i])) ++i;
        size_t b = i;
        while (i < attrs.size() && !std::iswspace(attrs[i]) && attrs[i] != L'=') ++i;
        String name = attrs.substr(b, i - b);
        while (i < attrs.size() && std::iswspace(attrs[i])) ++i;
        if (i < attrs.size() && attrs[i] == L'=') {
            ++i;
            while (i < attrs.size() && std::iswspace(attrs[i])) ++i;
            wchar_t q = (i < attrs.size() && (attrs[i] == L'"' || attrs[i] == L'\'')) ? attrs[i++] : 0;
            size_t vb = i;
            if (q) { while (i < attrs.size() && attrs[i] != q) ++i; }
            else { while (i < attrs.size() && !std::iswspace(attrs[i])) ++i; }
            String val = attrs.substr(vb, i - vb);
            if (q && i < attrs.size()) ++i;
            if (_wcsicmp(name.c_str(), key) == 0) return val;
        } else if (name.find(L'=') != String::npos) {
            // 容错：name=value 无空格
            size_t eq = name.find(L'=');
            String n0 = name.substr(0, eq), v0 = name.substr(eq + 1);
            if (!v0.empty() && (v0[0] == L'"' || v0[0] == L'\'')) v0 = v0.substr(1, v0.size() - 2);
            if (_wcsicmp(n0.c_str(), key) == 0) return v0;
        }
    }
    return String();
}

// HTML 片段 -> 段落。titleOut 非空时提取 <title>
inline void htmlToBook(const String &html, Book &book, String *titleOut = nullptr) {
    int boldDepth = 0, italicDepth = 0, headingDepth = 0;
    std::vector<String> links;
    bool inHead = false, inTitle = false, inPre = false;
    String title;
    Paragraph cur;
    size_t i = 0, n = html.size();

    auto emit = [&](const String &raw) {
        if (raw.empty()) return;
        String txt = inPre ? raw : collapseSpace(decodeEntities(raw));
        if (txt.empty()) return;
        SpanKind k = SpanKind::Regular;
        if (headingDepth > 0) k = SpanKind::Title;
        else if (boldDepth > 0 && italicDepth > 0) k = SpanKind::BoldItalic;
        else if (boldDepth > 0) k = SpanKind::Bold;
        else if (italicDepth > 0) k = SpanKind::Italic;
        addText(cur, txt, k, links.empty() ? String() : links.back());
    };

    while (i < n) {
        if (html[i] != L'<') {
            size_t j = html.find(L'<', i);
            if (j == String::npos) j = n;
            String raw = html.substr(i, j - i);
            if (!inHead || inTitle) emit(raw);
            i = j;
            continue;
        }
        size_t j = html.find(L'>', i + 1);
        if (j == String::npos) { if (!inHead || inTitle) emit(html.substr(i)); break; }
        String inner = html.substr(i + 1, j - i - 1);
        i = j + 1;
        if (inner.empty() || inner[0] == L'!' || inner[0] == L'?') continue; // 注释/声明
        bool closing = inner[0] == L'/';
        if (closing) inner.erase(0, 1);
        TrimW(inner);
        size_t sp = inner.find_first_of(L" \t\r\n/");
        String name = ToLowerW(inner.substr(0, sp == String::npos ? inner.size() : sp));
        String attrs = sp == String::npos ? String() : inner.substr(sp);

        if (name == L"script" || name == L"style") {
            String endTag = L"</" + name + L">";
            size_t e = ToLowerW(html.substr(i)).find(endTag);
            i = (e == String::npos) ? n : i + e + endTag.size();
            continue;
        }
        if (name == L"br" || name == L"hr") { endPara(book, cur); continue; }
        if (name == L"img" && !closing) {
            String src = attrValue(attrs, L"src");
            TrimW(src);
            if (!src.empty()) addText(cur, src, SpanKind::Image);
            continue;
        }
        if (name == L"title") {
            if (!closing) { inTitle = true; title.clear(); }
            else { inTitle = false; if (titleOut) *titleOut = title; }
            continue;
        }
        if (name == L"head") { inHead = !closing; continue; }

        bool block = name == L"p" || name == L"div" || name == L"li" ||
                     name == L"tr" || name == L"blockquote" || name == L"table" ||
                     name == L"h1" || name == L"h2" || name == L"h3" ||
                     name == L"h4" || name == L"h5" || name == L"h6";
        if (block) endPara(book, cur);
        if (!name.empty() && name[0] == L'h' && name.size() == 2 &&
            name[1] >= L'1' && name[1] <= L'6') {
            if (!closing) ++headingDepth; else if (headingDepth > 0) --headingDepth;
        }
        if (name == L"b" || name == L"strong") {
            if (!closing) ++boldDepth; else if (boldDepth > 0) --boldDepth;
        }
        if (name == L"i" || name == L"em") {
            if (!closing) ++italicDepth; else if (italicDepth > 0) --italicDepth;
        }
        if (name == L"pre") inPre = !closing;
        if (name == L"a") {
            if (!closing) links.push_back(attrValue(attrs, L"href"));
            else if (!links.empty()) links.pop_back();
        }
    }
    endPara(book, cur);
}

// 大端读整数
inline unsigned be16(const AString &b, size_t p) {
    return (unsigned)(((unsigned char)b[p] << 8) | (unsigned char)b[p + 1]);
}
inline unsigned long be32(const AString &b, size_t p) {
    return ((unsigned long)(unsigned char)b[p] << 24) |
           ((unsigned long)(unsigned char)b[p + 1] << 16) |
           ((unsigned long)(unsigned char)b[p + 2] << 8) |
           (unsigned long)(unsigned char)b[p + 3];
}
inline unsigned le16(const AString &b, size_t p) {
    return (unsigned)((unsigned char)b[p] | ((unsigned char)b[p + 1] << 8));
}

} // namespace fmt
} // namespace rd
