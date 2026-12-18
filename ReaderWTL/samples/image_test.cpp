// image_test.cpp - 验证图片数据链路：Image span 的 id 能在 book.images 找到且 data 非空
#include "../src/core/Common.h"
#include "../src/archive/Archive.h"
#include "../src/formats/Epub.h"
#include <cstdio>
#include <clocale>

using namespace rd;
int main() {
    setlocale(LC_ALL, "");
    const wchar_t *path = L"samples/工作、消费主义和新穷人 = Work, Consumerism and the New Poor ([英] 齐格蒙特・鲍曼 (Zygmunt Bauman) 著  郭楠 译) (z-library.sk, 1lib.sk, z-lib.sk).epub";
    EpubFormat f; Book book; book.path = path;
    Archive *ar = openArchive(path);
    if (!ar) { printf("openArchive FAIL\n"); return 1; }
    f.readMeta(path, ar, book);
    // 扫描所有章，找含 Image span 且图片已加载的
    int totalImageSpans = 0, loadedImages = 0, maxData = 0;
    for (size_t c = 0; c < book.chapterFiles.size(); ++c) {
        book.loadedChapter = (int)c;
        f.loadModel(path, ar, book);
        for (size_t p = 0; p < book.paragraphs.size(); ++p)
            for (size_t s = 0; s < book.paragraphs[p].spans.size(); ++s)
                if (book.paragraphs[p].spans[s].kind == SpanKind::Image) {
                    ++totalImageSpans;
                    const String &id = book.paragraphs[p].spans[s].text;
                    auto it = book.images.find(id);
                    if (it != book.images.end() && it->second.loaded && !it->second.data.empty()) {
                        ++loadedImages;
                        if ((int)it->second.data.size() > maxData) maxData = (int)it->second.data.size();
                    }
                }
    }
    printf("image spans=%d loaded=%d maxData=%d bytes\n", totalImageSpans, loadedImages, maxData);
    printf("book.images entries=%zu\n", book.images.size());
    delete ar;
    return (totalImageSpans > 0 && loadedImages > 0) ? 0 : 2;
}
