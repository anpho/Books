// Epub.cpp - 只读 container.xml/OPF/NCX 建目录，正文与图片按章解压，保证秒开。

#include "Epub.h"
#include "HtmlToModel.h"
#include "../archive/Archive.h"
#include "../core/Xml.h"

#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace rd {
namespace {

AString localName(const AString &tag) {
    size_t p = tag.find_last_of(':');
    return p == AString::npos ? tag : tag.substr(p + 1);
}

AString getAttr(const std::map<AString, AString> &attrs, const char *key) {
    std::map<AString, AString>::const_iterator it = attrs.find(key);
    if (it != attrs.end()) return it->second;
    AString k(key);
    for (it = attrs.begin(); it != attrs.end(); ++it)
        if (localName(it->first) == k) return it->second;
    return AString();
}

AString cleanTextA(const AString &s) {
    AString r;
    bool pending = false;
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned char c = (unsigned char)s[i];
        if (c <= 0x20 || c == 0x7f) { pending = !r.empty(); continue; }
        if (pending) { r.push_back(' '); pending = false; }
        r.push_back((char)c);
    }
    return r;
}

bool hasToken(const AString &s, const char *token) {
    AString l = ToLowerA(s);
    size_t start = 0;
    for (;;) {
        size_t p = l.find_first_of(" \t", start);
        AString part = l.substr(start, p == AString::npos ? AString::npos : p - start);
        if (part == token) return true;
        if (p == AString::npos) return false;
        start = p + 1;
    }
}

AString stripFragment(const AString &s) {
    size_t p = s.find_first_of("#?");
    return p == AString::npos ? s : s.substr(0, p);
}

bool readFileAll(const String &path, AString &out) {
    HANDLE h = ::CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ,
                             nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER li;
    if (!::GetFileSizeEx(h, &li) || li.QuadPart < 0 || li.QuadPart > (64LL << 20)) {
        ::CloseHandle(h);
        return false;
    }
    DWORD size = (DWORD)li.QuadPart;
    out.assign(size, '\0');
    DWORD got = 0;
    bool ok = size == 0 || ::ReadFile(h, &out[0], size, &got, nullptr) != FALSE;
    ::CloseHandle(h);
    if (!ok) out.clear();
    return ok;
}

// 统一 ZIP 成员与磁盘相对路径两种读取方式。
class Reader {
public:
    Reader(Archive *ar, const String &dir) : m_ar(ar), m_dir(dir) {}

    bool read(const AString &name, AString &out) const {
        if (m_ar) return m_ar->readEntry(name, out);
        if (name.empty() || name.find("://") != AString::npos) return false;
        String w = Utf8ToWide(name);
        for (size_t i = 0; i < w.size(); ++i)
            if (w[i] == L'/') w[i] = L'\\';
        String full = m_dir.empty() ? w : m_dir + L"\\" + w;
        return readFileAll(full, out);
    }

    bool findOpf(AString &out) const {
        if (m_ar) return m_ar->findBySuffix(".opf", out);
        if (m_dir.empty()) return false;
        WIN32_FIND_DATAW fd;
        HANDLE h = ::FindFirstFileW((m_dir + L"\\*.opf").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) return false;
        out = WideToUtf8(fd.cFileName);
        ::FindClose(h);
        return true;
    }

private:
    Archive *m_ar;
    String   m_dir;
};

class ContainerHandler : public XmlHandler {
public:
    AString rootfile;
    void startElement(const AString &tag,
                      const std::map<AString, AString> &attrs) override {
        if (localName(tag) == "rootfile") rootfile = getAttr(attrs, "full-path");
    }
    void endElement(const AString &) override {}
    void characters(const AString &) override {}
};

struct ManifestItem {
    AString href;
    AString mediaType;
    AString properties;
};

class OpfHandler : public XmlHandler {
public:
    String title, author, language;
    std::map<AString, ManifestItem> items;
    std::vector<AString> spine;
    AString ncxId;
    AString coverHref;

    const ManifestItem *findItem(const AString &id) const {
        std::map<AString, ManifestItem>::const_iterator it = items.find(id);
        if (it != items.end()) return &it->second;
        AString l = ToLowerA(id);
        for (it = items.begin(); it != items.end(); ++it)
            if (ToLowerA(it->first) == l) return &it->second;
        return nullptr;
    }

    void startElement(const AString &tag,
                      const std::map<AString, AString> &attrs) override {
        AString t = localName(tag);
        if (t == "metadata") { m_meta = true; return; }
        if (t == "manifest") { m_manifest = true; return; }
        if (t == "spine") { m_spine = true; ncxId = getAttr(attrs, "toc"); return; }

        if (m_meta) {
            if (t == "title")    { m_field = 1; m_text.clear(); return; }
            if (t == "creator")  { m_field = 2; m_text.clear(); return; }
            if (t == "language") { m_field = 3; m_text.clear(); return; }
        }
        if (m_manifest && t == "item") {
            AString id = getAttr(attrs, "id");
            if (!id.empty()) {
                ManifestItem mi;
                mi.href = getAttr(attrs, "href");
                mi.mediaType = getAttr(attrs, "media-type");
                mi.properties = getAttr(attrs, "properties");
                items[id] = mi;
            }
            return;
        }
        if (m_spine && t == "itemref") {
            AString idref = getAttr(attrs, "idref");
            if (!idref.empty()) spine.push_back(idref);
        }
    }

    void endElement(const AString &tag) override {
        AString t = localName(tag);
        if (t == "metadata")  { m_meta = false; return; }
        if (t == "manifest")  { m_manifest = false; return; }
        if (t == "spine")     { m_spine = false; return; }
        if (m_field) {
            if ((m_field == 1 && t == "title") ||
                (m_field == 2 && t == "creator") ||
                (m_field == 3 && t == "language")) {
                String w = Utf8ToWide(cleanTextA(m_text));
                if (!w.empty()) {
                    if (m_field == 1 && title.empty()) title = w;
                    else if (m_field == 2) {
                        if (author.empty()) author = w;
                        else { author += L", "; author += w; }
                    } else if (m_field == 3 && language.empty()) language = w;
                }
                m_field = 0;
                m_text.clear();
            }
        }
    }

    void characters(const AString &text) override {
        if (m_field) m_text += text;
    }

    void finish() {
        if (ncxId.empty()) {
            for (std::map<AString, ManifestItem>::const_iterator it = items.begin();
                 it != items.end(); ++it) {
                if (ToLowerA(it->second.mediaType) == "application/x-dtbncx+xml" ||
                    EndsWithI(Utf8ToWide(it->second.href), L".ncx")) {
                    ncxId = it->first;
                    break;
                }
            }
        }
        for (std::map<AString, ManifestItem>::const_iterator it = items.begin();
             it != items.end(); ++it) {
            if (hasToken(it->second.properties, "cover") &&
                ToLowerA(it->second.mediaType).find("image/") == 0) {
                coverHref = it->second.href;
                break;
            }
        }
    }

private:
    bool m_meta = false, m_manifest = false, m_spine = false;
    int  m_field = 0; // 1 title 2 creator 3 language
    AString m_text;
};

struct NavPoint {
    AString src;
    String  title;
    int     level = 0;
    size_t  anchor = 0;   // NCX 文档序中的稳定标识
};

class NcxHandler : public XmlHandler {
public:
    std::vector<NavPoint> points;

    void startElement(const AString &tag,
                      const std::map<AString, AString> &attrs) override {
        AString t = localName(tag);
        if (t == "navPoint") {
            NavPoint np;
            np.level = (int)m_stack.size();
            np.anchor = m_nextAnchor++;
            m_stack.push_back(np);
            return;
        }
        if (m_stack.empty()) return;
        if (t == "text") { m_text.clear(); m_inText = true; return; }
        if (t == "content") m_stack.back().src = getAttr(attrs, "src");
    }
    void endElement(const AString &tag) override {
        AString t = localName(tag);
        if (t == "text") {
            if (m_inText && !m_stack.empty())
                m_stack.back().title = Utf8ToWide(cleanTextA(m_text));
            m_inText = false;
            return;
        }
        if (t == "navPoint" && !m_stack.empty()) {
            points.push_back(m_stack.back());
            m_stack.pop_back();
        }
    }
    void characters(const AString &text) override {
        if (m_inText) m_text += text;
    }

private:
    std::vector<NavPoint> m_stack;
    AString m_text;
    bool m_inText = false;
    size_t m_nextAnchor = 0;
};

int chapterIndexOf(const std::vector<String> &chapters, const String &full) {
    for (size_t i = 0; i < chapters.size(); ++i)
        if (chapters[i] == full) return (int)i;
    String tail = full;
    size_t p = tail.find_last_of(L"\\/");
    if (p != String::npos) tail = tail.substr(p + 1);
    for (size_t i = 0; i < chapters.size(); ++i) {
        String c = chapters[i];
        size_t q = c.find_last_of(L"\\/");
        if (q != String::npos) c = c.substr(q + 1);
        if (_wcsicmp(c.c_str(), tail.c_str()) == 0) return (int)i;
    }
    return -1;
}

// 取段落中真正的标题文字（Section 片段），用于与 NCX 标题做文本匹配。
String sectionText(const Paragraph &para) {
    String s;
    for (size_t i = 0; i < para.spans.size(); ++i)
        if (para.spans[i].kind == SpanKind::Section) s += para.spans[i].text;
    TrimW(s);
    return s;
}

String normalizedTitle(const String &s) {
    String r = s;
    TrimW(r);
    return r;
}

bool titlesMatch(const String &tocTitle, const String &sectionTitle) {
    if (tocTitle.empty() || sectionTitle.empty()) return false;
    if (tocTitle == sectionTitle) return true;
    // NCX 标题常带“第X章 ”前缀或副标题，做保守的双向包含匹配。
    return tocTitle.find(sectionTitle) != String::npos ||
           sectionTitle.find(tocTitle) != String::npos;
}

// 已加载某章后，为该章的每个 TOC 项重新计算 paragraph（当前章内的段落下标）。
// chapter/anchor 是 readMeta 阶段确定的恒定字段，这里只写 paragraph。
void recomputeChapterToc(Book &book, int chapter) {
    struct Entry { size_t index; size_t anchor; };
    std::vector<Entry> entries;
    for (size_t i = 0; i < book.toc.size(); ++i) {
        if (book.toc[i].chapter == chapter) {
            Entry e = { i, book.toc[i].anchor };
            entries.push_back(e);
        }
    }
    if (entries.empty()) return;
    std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) {
        return a.anchor != b.anchor ? a.anchor < b.anchor : a.index < b.index;
    });

    const size_t n = book.paragraphs.size();
    std::vector<size_t> sections;
    for (size_t i = 0; i < n; ++i) {
        for (size_t s = 0; s < book.paragraphs[i].spans.size(); ++s) {
            if (book.paragraphs[i].spans[s].kind == SpanKind::Section) {
                sections.push_back(i);
                break;
            }
        }
    }

    std::vector<char> sectionUsed(sections.size(), 0);
    std::vector<char> paraUsed(n, 0);
    std::vector<char> matched(entries.size(), 0);

    // 首选：标题文字与本章 Section 段落直接对应。
    for (size_t k = 0; k < entries.size(); ++k) {
        String t = normalizedTitle(book.toc[entries[k].index].title);
        if (t.empty()) continue;
        for (size_t s = 0; s < sections.size(); ++s) {
            if (sectionUsed[s]) continue;
            if (titlesMatch(t, sectionText(book.paragraphs[sections[s]]))) {
                size_t p = sections[s];
                book.toc[entries[k].index].paragraph = p;
                sectionUsed[s] = 1;
                if (p < n) paraUsed[p] = 1;
                matched[k] = 1;
                break;
            }
        }
    }

    // 兜底：按 anchor 次序映射到剩余 Section 段落；不足时均匀散布到正文段落。
    size_t pending = 0;
    for (size_t k = 0; k < entries.size(); ++k) if (!matched[k]) ++pending;
    size_t rank = 0;
    for (size_t k = 0; k < entries.size(); ++k) {
        if (matched[k]) continue;
        TocItem &item = book.toc[entries[k].index];
        size_t target = 0;
        size_t s = 0;
        while (s < sections.size() && sectionUsed[s]) ++s;
        if (s < sections.size()) {
            target = sections[s];
            sectionUsed[s] = 1;
        } else if (n > 0) {
            target = ((rank + 1) * (n - 1)) / (pending + 1);
            // 线性探测避开已被其它目录项占用的段落。
            for (size_t step = 0; step < n && paraUsed[target]; ++step)
                target = (target + 1) % n;
        }
        item.paragraph = n ? std::min(target, n - 1) : 0;
        if (target < n) paraUsed[target] = 1;
        ++rank;
    }
}

} // namespace

bool EpubFormat::accepts(const String &path) const {
    return EndsWithI(path, L".epub") || EndsWithI(path, L".oeb") || EndsWithI(path, L".opf");
}

bool EpubFormat::readMeta(const String &path, Archive *ar, Book &book) {
    std::unique_ptr<Archive> owned;
    Archive *use = ar;
    if (!use) {
        owned.reset(openArchive(path));
        use = owned.get();
    }
    Reader reader(use, use ? String() : DirNameOf(path));

    // 只定位并读取 container.xml + OPF；绝不触碰任何 XHTML 正文。
    AString opfPath;
    if (use) {
        AString container;
        if (use->readEntry("META-INF/container.xml", container)) {
            ContainerHandler ch;
            AString err;
            parseXml(container, ch, &err);
            opfPath = ch.rootfile;
        }
        if (opfPath.empty()) use->findBySuffix(".opf", opfPath);
    } else {
        reader.findOpf(opfPath);
    }
    if (opfPath.empty()) return false;

    AString opfBytes;
    if (!reader.read(opfPath, opfBytes)) return false;
    OpfHandler oh;
    AString err;
    parseXml(opfBytes, oh, &err);
    oh.finish();

    book.clear();
    book.path = path;
    book.title = oh.title;
    book.author = oh.author;
    book.language = oh.language;
    book.lazy = true;
    book.loadedChapter = -1;

    for (size_t i = 0; i < oh.spine.size(); ++i) {
        const ManifestItem *mi = oh.findItem(oh.spine[i]);
        if (!mi || mi->href.empty()) continue;
        AString href = resolveHref(opfPath, mi->href);
        if (href.empty()) continue;
        book.chapterFiles.push_back(Utf8ToWide(href));
    }

    std::vector<int> tocChapters;
    const ManifestItem *ncxItem = oh.findItem(oh.ncxId);
    if (ncxItem && !ncxItem->href.empty()) {
        AString ncxPath = resolveHref(opfPath, ncxItem->href);
        AString ncxBytes;
        if (reader.read(ncxPath, ncxBytes)) {
            NcxHandler nh;
            AString ncxErr;
            parseXml(ncxBytes, nh, &ncxErr);
            for (size_t i = 0; i < nh.points.size(); ++i) {
                const NavPoint &np = nh.points[i];
                AString src = stripFragment(np.src);
                AString full = src.empty() ? AString() : resolveHref(ncxPath, src);
                int idx = chapterIndexOf(book.chapterFiles, Utf8ToWide(full));
                TocItem ti;
                ti.title = np.title;
                ti.level = np.level;
                ti.chapter = idx < 0 ? 0 : idx;  // 恒定语义：所属 spine 章节
                ti.anchor = np.anchor;          // NCX 文档序，稳定标识
                // paragraph 保持 0：readMeta 阶段绝不写入章节序号。
                book.toc.push_back(ti);
                tocChapters.push_back(idx);
            }
        }
    }
    m_tocChapters[path] = tocChapters;

    // 封面：manifest 中 media-type=image/* 且 properties 含 cover。
    if (!oh.coverHref.empty()) {
        AString coverPath = resolveHref(opfPath, oh.coverHref);
        AString bytes;
        if (reader.read(coverPath, bytes)) {
            String id = Utf8ToWide(coverPath);
            ImageRes img;
            img.id = id;
            img.mime = L"image/*";
            for (std::map<AString, ManifestItem>::const_iterator it = oh.items.begin();
                 it != oh.items.end(); ++it) {
                if (it->second.href == oh.coverHref) {
                    img.mime = Utf8ToWide(it->second.mediaType);
                    break;
                }
            }
            img.data.assign(bytes.begin(), bytes.end());
            img.loaded = true;
            book.images[id] = img;
        }
    }
    return true;
}

bool EpubFormat::loadModel(const String &path, Archive *ar, Book &book) {
    if (book.chapterFiles.empty()) return false;

    // 首次打开（loadedChapter<0）：spine 的 0..N 常是封面/书名/版权/目录页，
    // 正文为空。按顺序探测第一个真正产生正文段落的章节，避免"目录正常但正文空白"。
    // 限制探测上限保证秒开：这些前置页都是很小的 XHTML，实测耗时可忽略。
    const int kMaxProbe = 12;
    bool firstOpen = book.loadedChapter < 0;
    int start = 0;
    if (!firstOpen) {
        start = book.loadedChapter;
        if (start < 0 || start >= (int)book.chapterFiles.size()) start = 0;
    }

    std::unique_ptr<Archive> owned;
    Archive *use = ar;
    if (!use) {
        owned.reset(openArchive(path));
        use = owned.get();
    }
    Reader reader(use, use ? String() : DirNameOf(path));

    int idx = start;
    int probes = 0;
    for (;;) {
        if (idx < 0 || idx >= (int)book.chapterFiles.size()) break;
        String chapter = book.chapterFiles[idx];
        AString name = WideToUtf8(chapter);
        AString bytes;
        book.paragraphs.clear();
        if (reader.read(name, bytes)) {
            htmlToModel(bytes, name, book, book.paragraphs);
        }
        // 正文判定：封面/书名/版权页往往只有 1~2 段极短文字。要求累计正文
        // 达一定规模，才认为是真正的正文章，避免跳到"书名页"就停下。
        size_t chars = 0;
        for (size_t k = 0; k < book.paragraphs.size(); ++k)
            for (size_t s = 0; s < book.paragraphs[k].spans.size(); ++s)
                chars += book.paragraphs[k].spans[s].text.size();
        if (!firstOpen || chars >= 40) break;
        if (++probes >= kMaxProbe) break;
        ++idx;
    }
    book.loadedChapter = idx;

    // 只为本章实际引用的图片解压字节；已载入的（含封面）跳过。
    for (std::map<String, ImageRes>::iterator it = book.images.begin();
         it != book.images.end(); ++it) {
        if (it->second.loaded) continue;
        AString member = WideToUtf8(it->first);
        AString imgBytes;
        if (reader.read(member, imgBytes)) {
            it->second.data.assign(imgBytes.begin(), imgBytes.end());
            it->second.loaded = true;
        }
    }

    // 首页探测可能把 loadedChapter 推进到其它章；只重算“当前已加载章”的 TOC 项。
    // 其它章的 paragraph 保持 0，待 MainFrame 按 toc[i].chapter 加载后再算。
    recomputeChapterToc(book, idx);
    return true;
}

IFormat *createEpubFormat() { return new EpubFormat(); }

} // namespace rd
