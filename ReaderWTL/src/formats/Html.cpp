// Html.cpp - HTML/XHTML 转段落：优先复用共享转换器，畸形 HTML 回退内建解析
#include "Html.h"
#include "FormatCommon.h"
#include "HtmlToModel.h"

namespace rd {
namespace {

// 共享转换器只把标题标成 Section，不生成目录；这里按段落顺序补出 TOC。
void appendTocFromSections(Book &book) {
    if (!book.toc.empty()) return;
    for (size_t i = 0; i < book.paragraphs.size(); ++i) {
        const Paragraph &p = book.paragraphs[i];
        String title;
        for (size_t s = 0; s < p.spans.size(); ++s)
            if (p.spans[s].kind == SpanKind::Section) title += p.spans[s].text;
        TrimW(title);
        if (title.empty()) continue;
        TocItem item;
        item.title = title;
        item.paragraph = i;
        item.level = 0;      // HTML 标题层级暂按扁平处理
        item.chapter = 0;    // 非懒加载格式：全文单章
        item.anchor = book.toc.size(); // TOC 序号作为稳定标识
        book.toc.push_back(item);
    }
}

bool build(const String &path, Book &book) {
    AString bytes;
    if (!fmt::readFileBytes(path, bytes)) return false;
    book.clear();
    book.path = path;

    String html = detectAndDecode(bytes);
    // 共享转换器走 SAX，要求文档良构；失败时（空结果）用自包含 HTML 扫描器兜底
    htmlToModel(WideToUtf8(html), WideToUtf8(FileNameOf(path)),
                book, book.paragraphs);
    if (book.paragraphs.empty()) {
        String title;
        fmt::htmlToBook(html, book, &title);
        if (!title.empty()) book.title = title;
    }
    if (book.title.empty()) book.title = BaseNameOf(path);
    appendTocFromSections(book);
    book.lazy = false;
    return true;
}

} // namespace

bool HtmlFormat::accepts(const String &path) const {
    return EndsWithI(path, L".html") || EndsWithI(path, L".htm") ||
           EndsWithI(path, L".xhtml");
}

bool HtmlFormat::readMeta(const String &path, Archive *ar, Book &book) {
    (void)ar;
    return build(path, book);
}

bool HtmlFormat::loadModel(const String &path, Archive *ar, Book &book) {
    (void)ar;
    if (!book.paragraphs.empty()) return true;
    return build(path, book);
}

} // namespace rd
