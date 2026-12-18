// HtmlToModel.cpp - 用 XmlHandler 将 XHTML 的标题/段落/样式/图片转成 rd::Paragraph。

#include "HtmlToModel.h"
#include "../core/Xml.h"

#include <map>
#include <vector>

namespace rd {
namespace {

// 去掉命名空间前缀：opf:item -> item，保留 dc:title 的本地名 title。
AString localName(const AString &tag) {
    size_t p = tag.find_last_of(':');
    return p == AString::npos ? tag : tag.substr(p + 1);
}

// 属性先按原名取，未命中再按本地名匹配（兼容带前缀属性）。
AString getAttr(const std::map<AString, AString> &attrs, const char *key) {
    std::map<AString, AString>::const_iterator it = attrs.find(key);
    if (it != attrs.end()) return it->second;
    AString k(key);
    for (it = attrs.begin(); it != attrs.end(); ++it) {
        if (localName(it->first) == k) return it->second;
    }
    return AString();
}

// 折叠空白并去首尾空白，实体已由 parseXml 解码。
String normText(const AString &s) {
    String w = Utf8ToWide(s);
    String r;
    bool pendingSpace = false;
    for (size_t i = 0; i < w.size(); ++i) {
        wchar_t c = w[i];
        if (c == L' ' || c == L'\t' || c == L'\r' || c == L'\n') {
            pendingSpace = !r.empty();
            continue;
        }
        if (pendingSpace) { r.push_back(L' '); pendingSpace = false; }
        r.push_back(c);
    }
    return r;
}

String mimeOf(const AString &name) {
    AString l = ToLowerA(name);
    size_t q = l.find_first_of("#?");
    if (q != AString::npos) l.erase(q);
    if (l.size() >= 5 && l.compare(l.size() - 5, 5, ".jpeg") == 0) return L"image/jpeg";
    if (l.size() >= 4 && l.compare(l.size() - 4, 4, ".jpg") == 0)  return L"image/jpeg";
    if (l.size() >= 4 && l.compare(l.size() - 4, 4, ".png") == 0)  return L"image/png";
    if (l.size() >= 4 && l.compare(l.size() - 4, 4, ".gif") == 0)  return L"image/gif";
    if (l.size() >= 4 && l.compare(l.size() - 4, 4, ".svg") == 0)  return L"image/svg+xml";
    if (l.size() >= 5 && l.compare(l.size() - 5, 5, ".webp") == 0) return L"image/webp";
    return L"image/*";
}

class HtmlHandler : public XmlHandler {
public:
    HtmlHandler(const AString &base, Book &book, std::vector<Paragraph> &out)
        : m_base(base), m_book(book), m_out(out),
          m_bold(0), m_italic(0), m_heading(0),
          m_inTitle(false), m_skip(0), m_haveCur(false) {}

    void startElement(const AString &tag,
                      const std::map<AString, AString> &attrs) override {
        AString t = localName(tag);
        if (m_skip) return;
        if (t == "title") { m_inTitle = true; return; }
        if (t == "script" || t == "style") { ++m_skip; return; }

        if (t.size() == 2 && t[0] == 'h' && t[1] >= '1' && t[1] <= '6') {
            endPara();
            m_heading = t[1] - '0';
            m_haveCur = true;
            return;
        }
        if (t == "p" || t == "div" || t == "blockquote") {
            endPara();
            m_haveCur = true;
            return;
        }
        if (t == "br") { endPara(); m_haveCur = true; return; }
        if (t == "b" || t == "strong") { ++m_bold; return; }
        if (t == "i" || t == "em") { ++m_italic; return; }
        if (t == "a") { m_href = getAttr(attrs, "href"); return; }
        if (t == "img") {
            AString src = getAttr(attrs, "src");
            if (!src.empty()) {
                AString id = resolveHref(m_base, src);
                String wid = Utf8ToWide(id);
                if (!wid.empty() && m_book.images.find(wid) == m_book.images.end()) {
                    ImageRes img;
                    img.id = wid;
                    img.mime = mimeOf(id);
                    img.loaded = false;
                    m_book.images[wid] = img;
                }
                Span sp;
                sp.kind = SpanKind::Image;
                sp.text = wid;
                ensureCur();
                m_cur.spans.push_back(sp);
            }
            return;
        }
        // meta/link/head 等不产生内容。
    }

    void endElement(const AString &tag) override {
        AString t = localName(tag);
        if (t == "title") { m_inTitle = false; return; }
        if (t == "script" || t == "style") { if (m_skip) --m_skip; return; }
        if (m_skip) return;
        if (t.size() == 2 && t[0] == 'h' && t[1] >= '1' && t[1] <= '6') {
            endPara(); m_heading = 0; return;
        }
        if (t == "p" || t == "div" || t == "blockquote" || t == "br") {
            endPara(); return;
        }
        if (t == "b" || t == "strong") { if (m_bold) --m_bold; return; }
        if (t == "i" || t == "em") { if (m_italic) --m_italic; return; }
        if (t == "a") { m_href.clear(); return; }
    }

    void characters(const AString &text) override {
        if (m_skip) return;
        String w = normText(text);
        if (w.empty()) return;
        if (m_inTitle) {
            if (m_book.title.empty()) m_book.title = w;
            return;
        }
        Span sp;
        sp.text = w;
        if (m_heading) {
            sp.kind = SpanKind::Section;
            sp.fontSizeDelta = (7 - m_heading) * 2;
        } else if (m_bold && m_italic) {
            sp.kind = SpanKind::BoldItalic;
        } else if (m_bold) {
            sp.kind = SpanKind::Bold;
        } else if (m_italic) {
            sp.kind = SpanKind::Italic;
        } else if (!m_href.empty()) {
            sp.kind = SpanKind::Link;
            sp.href = Utf8ToWide(m_href);
        }
        ensureCur();
        m_cur.spans.push_back(sp);
    }

    void finish() { endPara(); }

private:
    void ensureCur() {
        if (!m_haveCur) { m_cur = Paragraph(); m_haveCur = true; }
    }
    void endPara() {
        if (m_haveCur && !m_cur.empty()) m_out.push_back(m_cur);
        m_cur = Paragraph();
        m_haveCur = false;
    }

    AString             m_base;
    Book               &m_book;
    std::vector<Paragraph> &m_out;
    Paragraph           m_cur;
    int                 m_bold;
    int                 m_italic;
    int                 m_heading;
    bool                m_inTitle;
    int                 m_skip;
    bool                m_haveCur;
    AString             m_href;
};

} // namespace

AString resolveHref(const AString &base, const AString &href) {
    if (href.empty()) return base;
    AString h = href;
    size_t cut = h.find_first_of("#?");
    if (cut != AString::npos) h.erase(cut);
    if (h.empty()) return base;

    size_t colon = h.find(':');
    size_t slash = h.find('/');
    if (h[0] == '/' || (colon != AString::npos && (slash == AString::npos || colon < slash)))
        return h; // 绝对 URL / data URI

    size_t last = base.find_last_of('/');
    AString dir = last == AString::npos ? AString() : base.substr(0, last + 1);
    AString combined = dir + h;

    std::vector<AString> segs;
    size_t start = 0;
    for (;;) {
        size_t p = combined.find('/', start);
        AString s = combined.substr(start, p == AString::npos ? AString::npos : p - start);
        if (!s.empty() && s != ".") {
            if (s == "..") { if (!segs.empty()) segs.pop_back(); }
            else segs.push_back(s);
        }
        if (p == AString::npos) break;
        start = p + 1;
    }
    AString r;
    for (size_t i = 0; i < segs.size(); ++i) { if (i) r += '/'; r += segs[i]; }
    return r;
}

void htmlToModel(const AString &html, const AString &baseName,
                 Book &book, std::vector<Paragraph> &out) {
    HtmlHandler h(baseName, book, out);
    AString error;
    parseXml(html, h, &error); // 容错：即使文档局部畸形，也保留已解析出的段落。
    h.finish();
}

} // namespace rd
