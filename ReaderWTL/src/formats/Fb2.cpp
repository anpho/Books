// Fb2.cpp - FictionBook2 解析：description 元数据、section 目录与内联样式
#include "Fb2.h"
#include "FormatCommon.h"
#include "../core/Xml.h"

namespace rd {
namespace {

AString localName(const AString &tag) {
    size_t p = tag.find(':');
    return p == AString::npos ? tag : tag.substr(p + 1);
}

struct Section {
    String title;
    size_t para = 0;
    int level = 0;
};

class Fb2Handler : public XmlHandler {
public:
    explicit Fb2Handler(Book &book) : m_book(&book) {}

    void startElement(const AString &tag, const std::map<AString, AString> &attrs) override {
        AString t = localName(tag);
        m_stack.push_back(t);
        if (t == "body") m_inBody = true;
        if (t == "a") m_hrefs.push_back(Utf8ToWide(attr(attrs, "href")));
        if (t == "image") {
            String href = Utf8ToWide(attr(attrs, "href"));
            if (!href.empty() && href[0] == L'#') href.erase(0, 1);
            if (!href.empty()) fmt::addText(m_cur, href, SpanKind::Image);
        }
        if (t == "section") {
            Section sec;
            sec.para = m_book->paragraphs.size();
            for (const AString &s : m_stack) if (s == "section") ++sec.level;
            if (sec.level > 0) --sec.level; // 归一化到契约的 0=顶层、1=子级
            m_sections.push_back(sec);
        }
        if (t == "p") {
            fmt::endPara(*m_book, m_cur);
            if (m_inTitle) m_titlePara = m_book->paragraphs.size();
        }
        if (t == "title" && has("section")) { m_inTitle = true; m_titleBuf.clear(); }
        if (t == "book-title" || t == "lang" ||
            t == "first-name" || t == "last-name" || t == "middle-name") {
            m_field = t;
            m_fieldBuf.clear();
        }
        if (t == "sequence") {
            AString seq = attr(attrs, "name");
            if (!seq.empty()) m_book->series = Utf8ToWide(seq);
        }
    }

    void endElement(const AString &tag) override {
        AString t = localName(tag);
        if (t == "a" && !m_hrefs.empty()) m_hrefs.pop_back();
        if (t == "p") fmt::endPara(*m_book, m_cur);
        if (t == "title" && m_inTitle) {
            String title = m_titleBuf;
            TrimW(title);
            if (!title.empty() && !m_sections.empty()) {
                Section &sec = m_sections.back();
                if (sec.title.empty()) {
                    sec.title = title;
                    TocItem item;
                    item.title = title;
                    item.paragraph = m_titlePara > sec.para ? m_titlePara : sec.para;
                    item.level = sec.level;
                    item.chapter = 0; // 非懒加载格式：全文单章
                    item.anchor = m_book->toc.size(); // TOC 序号作为稳定标识
                    m_book->toc.push_back(item);
                }
            }
            m_inTitle = false;
        }
        if (!m_field.empty() && t == m_field) {
            String v = m_fieldBuf;
            TrimW(v);
            if (t == "book-title") m_book->title = v;
            else if (t == "lang") m_book->language = v;
            else if (!v.empty()) {
                if (!m_book->author.empty()) m_book->author += L" ";
                m_book->author += v;
            }
            m_field.clear();
        }
        if (t == "body") m_inBody = false;
        if (t == "section" && !m_sections.empty()) m_sections.pop_back();
        for (int i = (int)m_stack.size() - 1; i >= 0; --i) {
            if (m_stack[i] == t) { m_stack.resize((size_t)i); break; }
        }
    }

    void characters(const AString &text) override {
        String w = Utf8ToWide(text);
        if (w.empty()) return;
        if (m_inTitle) m_titleBuf += w;
        if (!m_field.empty()) m_fieldBuf += w;
        if (!m_inBody || has("binary")) return;

        bool bold = has("strong") || has("b");
        bool italic = has("emphasis") || has("i");
        SpanKind kind = SpanKind::Regular;
        if (bold && italic) kind = SpanKind::BoldItalic;
        else if (bold) kind = SpanKind::Bold;
        else if (italic) kind = SpanKind::Italic;
        else if (has("title")) kind = SpanKind::Title;
        String href = (has("a") && !m_hrefs.empty()) ? m_hrefs.back() : String();
        fmt::addText(m_cur, w, kind, href);
    }

    void finish() { fmt::endPara(*m_book, m_cur); }

private:
    bool has(const AString &tag) const {
        for (const AString &s : m_stack) if (s == tag) return true;
        return false;
    }

    Book *m_book;
    std::vector<AString> m_stack;
    std::vector<String> m_hrefs;
    std::vector<Section> m_sections;
    Paragraph m_cur;
    String m_titleBuf;
    size_t m_titlePara = 0;
    bool m_inTitle = false;
    bool m_inBody = false;
    AString m_field;
    String m_fieldBuf;
};

bool build(const String &path, Book &book) {
    AString bytes;
    if (!fmt::readFileBytes(path, bytes)) return false;
    book.clear();
    book.path = path;
    Fb2Handler handler(book);
    if (!parseXml(bytes, handler)) return false;
    handler.finish();
    book.lazy = false;
    return true;
}

} // namespace

bool Fb2Format::accepts(const String &path) const {
    return EndsWithI(path, L".fb2");
}

bool Fb2Format::readMeta(const String &path, Archive *ar, Book &book) {
    (void)ar;
    return build(path, book);
}

bool Fb2Format::loadModel(const String &path, Archive *ar, Book &book) {
    (void)ar;
    if (!book.paragraphs.empty()) return true;
    return build(path, book);
}

} // namespace rd
