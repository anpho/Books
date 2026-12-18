// TextModel.h - 书籍文档模型（迁移自 FBReader BookModel/ZLTextModel 的精简形态）
#pragma once
#include "../core/Common.h"
#include <map>

namespace rd {

// 文本片段的语义种类（对应 FBTextKind 的精简集）
enum class SpanKind : BYTE {
    Regular = 0,
    Title, Subtitle, Section,          // 标题层级
    Bold, Italic, BoldItalic,
    Link, Image, Code,
    Footnote, Emphasis
};

// 一个带样式的行内片段
struct Span {
    SpanKind kind = SpanKind::Regular;
    String   text;        // Image 时为图片 id
    String   href;        // Link 目标
    COLORREF color = 0xFFFFFFFF; // 0xFFFFFFFF = 继承主题色
    int      fontSizeDelta = 0;   // 相对基础字号的偏移(像素)
};

// 一个段落（对齐方式对应 FBReader AlignmentOption）
enum class Align : BYTE { Left = 0, Right, Center, Justify };
struct Paragraph {
    Align align = Align::Justify;
    int   spaceBefore = 0;   // 段前距(百分比, 100=1倍行距)
    int   spaceAfter = 0;
    int   leftIndent = 0;
    int   firstLineIndent = 0;
    std::vector<Span> spans;
    bool empty() const { return spans.empty(); }
};

// 目录项：指向正文段落序号
struct TocItem {
    String title;
    size_t paragraph = 0;   // 正文中该标题所在段落下标（仅当前已加载章有效）
    int    level = 0;       // 目录层级：0=顶层，1=子级...（用于树形缩进）
    int    chapter = 0;     // 该目录项所属章节序号（恒定语义，loadModel 不得改写）
    size_t anchor = 0;      // 该标题在原章内的序号，供跨章加载后重新定位
};

// 图片资源（按 id 索引，按需解码）
struct ImageRes {
    String   id;
    String   mime;
    Bytes    data;          // 原始字节；由 UI 用系统 WIC/GDI+ 解码
    bool     loaded = false;
};

// 一本书的完整模型。EPUB 采用懒加载：open 只建目录与 spine 映射，
// 正文段落由 format 在 loadChapter() 时按章填充。
struct Book {
    String path;
    String title;
    String author;
    String language;
    String series;

    std::vector<Paragraph>       paragraphs;   // 正文（单章或全文本）
    std::vector<TocItem>         toc;
    std::map<String, ImageRes>   images;

    // 懒加载上下文：EPUB 的章节文件路径列表 + 当前已加载章
    std::vector<String> chapterFiles;   // zip 成员名(如 "OEBPS/c1.xhtml")或磁盘相对路径
    int  loadedChapter = -1;
    bool lazy = false;                  // true = 按章懒加载

    void clear() {
        title.clear(); author.clear(); language.clear(); series.clear();
        paragraphs.clear(); toc.clear(); images.clear();
        chapterFiles.clear(); loadedChapter = -1; lazy = false;
    }
};

} // namespace rd
