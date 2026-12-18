// Txt.cpp - 纯文本解析：编码探测、按空行分段、识别“第N章”目录
#include "Txt.h"
#include "FormatCommon.h"

namespace rd {
namespace {

// 判定一行是否为章节标题（中文“第…章/回/节/卷/部/篇”或 Chapter/Part N）
bool isChapterLine(const String &line) {
    String s = line;
    TrimW(s);
    if (s.empty() || s.size() > 80) return false;
    String low = ToLowerW(s);
    if (low.compare(0, 7, L"chapter") == 0) return true;
    if (low.compare(0, 4, L"part ") == 0) return true;
    // 使用码点避免源文件编码差异：第=0x7B2C 章=0x7AE0 回=0x56DE
    // 节=0x8282 卷=0x5377 部=0x90E8 篇=0x7BC7
    if (s[0] == (wchar_t)0x7B2C) {
        size_t lim = s.size() < 16 ? s.size() : 16;
        for (size_t i = 1; i < lim; ++i) {
            wchar_t c = s[i];
            if (c == (wchar_t)0x7AE0 || c == (wchar_t)0x56DE || c == (wchar_t)0x8282 ||
                c == (wchar_t)0x5377 || c == (wchar_t)0x90E8 || c == (wchar_t)0x7BC7) return true;
        }
    }
    if (s[0] == (wchar_t)0x7AE0 && s.size() > 1) return true;
    return false;
}

bool build(const String &path, Book &book) {
    AString bytes;
    if (!fmt::readFileBytes(path, bytes)) return false;
    book.clear();
    book.path = path;

    String text = detectAndDecode(bytes);
    std::vector<String> lines = fmt::splitLines(text);

    // title 取首个非空行
    for (const String &l : lines) {
        String t = l;
        TrimW(t);
        if (!t.empty()) { book.title = t; break; }
    }

    Paragraph cur;
    bool atGroupStart = true;
    for (const String &l : lines) {
        String t = l;
        TrimW(t);
        if (t.empty()) {
            fmt::endPara(book, cur);
            atGroupStart = true;
            continue;
        }
        if (atGroupStart && isChapterLine(t)) {
            TocItem item;
            item.title = t;
            item.paragraph = book.paragraphs.size();
            item.level = 0;      // TXT 目录为扁平结构
            item.chapter = 0;    // 非懒加载格式：全文单章
            item.anchor = book.toc.size(); // TOC 序号作为稳定标识
            book.toc.push_back(item);
        }
        fmt::addText(cur, cur.empty() ? t : (L"\n" + t));
        atGroupStart = false;
    }
    fmt::endPara(book, cur);
    book.lazy = false;
    return true;
}

} // namespace

bool TxtFormat::accepts(const String &path) const {
    return EndsWithI(path, L".txt") || EndsWithI(path, L".text");
}

bool TxtFormat::readMeta(const String &path, Archive *ar, Book &book) {
    (void)ar;
    return build(path, book);
}

bool TxtFormat::loadModel(const String &path, Archive *ar, Book &book) {
    (void)ar;
    if (!book.paragraphs.empty()) return true; // readMeta 已一次性载入
    return build(path, book);
}

} // namespace rd
