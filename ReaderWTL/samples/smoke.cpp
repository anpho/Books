// smoke.cpp - 命令行冒烟测试：验证 EPUB/TXT 解析正确性与加载耗时
#include "../src/core/Common.h"
#include "../src/archive/Archive.h"
#include "../src/formats/IFormat.h"
#include "../src/formats/Epub.h"
#include "../src/formats/Txt.h"
#include <cstdio>
#include <cwchar>

using namespace rd;

static int g_fail = 0;
static void check(bool ok, const char *what) {
    printf("  [%s] %s\n", ok ? "OK" : "FAIL", what);
    if (!ok) g_fail++;
}

int main() {
    // 测试文件路径（相对 smoke.exe 运行结果固定为工程根）
    // 换成一个真实 EPUB 即可测试 deflate 路径，例如 samples/ 下用户放的 EPUB
    String epub = L"samples/test.epub";
    String txt = L"samples/test.txt";

    // ---- EPUB：注册插件并走与 UI 完全相同的 readMeta/loadModel 路径 ----
    printf("=== EPUB: %ls ===\n", epub.c_str());
    EpubFormat epubFmt;
    Book book;
    book.path = epub;
    std::unique_ptr<Archive> ar(openArchive(epub));
    DWORD t0 = ::GetTickCount();
    bool metaOk = ar && epubFmt.readMeta(epub, ar.get(), book);
    DWORD tMeta = ::GetTickCount() - t0;
    check(metaOk, "EPUB readMeta (OPF only)");
    if (metaOk) {
        printf("  meta: chapters=%zu toc=%zu lazy=%d title_utf8bytes=%zu\n",
               book.chapterFiles.size(), book.toc.size(), (int)book.lazy,
               WideToUtf8(book.title).size());
        printf("  readMeta time: %lu ms, paragraphs before loadModel: %zu\n", tMeta, book.paragraphs.size());
        check(!book.chapterFiles.empty(), "EPUB spine has chapters");
        check(book.paragraphs.empty(), "EPUB lazy: no body parsed after readMeta");
        DWORD t1 = ::GetTickCount();
        // 第 0 章通常是封面/书名页（无正文），加载第 3 章验证真实正文
        book.loadedChapter = book.chapterFiles.size() > 3 ? 3 : (int)book.chapterFiles.size() - 1;
        bool modelOk = epubFmt.loadModel(epub, ar.get(), book);
        printf("  loadModel time: %lu ms, chapter=%d, paragraphs after: %zu\n",
               ::GetTickCount() - t1, book.loadedChapter, book.paragraphs.size());
        check(modelOk, "EPUB loadModel body chapter");
        check(!book.paragraphs.empty(), "EPUB body chapter has paragraphs");
        bool hasText = false;
        for (auto &p : book.paragraphs) for (auto &s : p.spans) if (!s.text.empty()) hasText = true;
        check(hasText, "EPUB body chapter has non-empty spans");
    }

    // ---- TXT ----
    if (!txt.empty() && FileExists(txt)) {
        printf("=== TXT: %ls ===\n", txt.c_str());
        TxtFormat txtFmt;
        Book b2; b2.path = txt;
        DWORD s0 = ::GetTickCount();
        bool m1 = txtFmt.readMeta(txt, nullptr, b2);
        bool m2 = txtFmt.loadModel(txt, nullptr, b2);
        printf("  TXT time: %lu ms, paragraphs=%zu, toc=%zu, title_utf8bytes=%zu\n",
               ::GetTickCount() - s0, b2.paragraphs.size(), b2.toc.size(),
               WideToUtf8(b2.title).size());
        check(m1 && m2, "TXT readMeta + loadModel");
        check(!b2.paragraphs.empty(), "TXT has paragraphs");
        bool zhOk = false;
        for (auto &p : b2.paragraphs) for (auto &s : p.spans)
            if (s.text.find(L"测试") != String::npos) zhOk = true;
        check(zhOk, "TXT Chinese decoded correctly");
    }

    printf("\nRESULT: %s (%d failures)\n", g_fail ? "FAILED" : "ALL PASSED", g_fail);
    return g_fail ? 1 : 0;
}
