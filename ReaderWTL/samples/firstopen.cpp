// firstopen.cpp - 模拟 GUI 首次打开流程：readMeta 后直接 loadModel，检查正文段落
#include "../src/core/Common.h"
#include "../src/archive/Archive.h"
#include "../src/formats/Epub.h"
#include <cstdio>
#include <clocale>

using namespace rd;
static int fails = 0;
static void ck(bool ok, const char *what) { printf("  [%s] %s\n", ok ? "OK" : "FAIL", what); if (!ok) ++fails; }

static void test(const wchar_t *path, const char *label, int expectMin) {
    printf("=== %s ===\n", label);
    EpubFormat f;
    Book book;
    book.path = path;
    Archive *ar = openArchive(path);
    ck(ar != nullptr, "openArchive");
    if (!ar) return;
    bool m = f.readMeta(path, ar, book);
    ck(m, "readMeta");
    // 关键：不设置 loadedChapter，完全模拟 GUI openBook()
    DWORD t0 = ::GetTickCount();
    bool lm = f.loadModel(path, ar, book);
    DWORD dt = ::GetTickCount() - t0;
    printf("  loadModel=%d time=%lums loadedChapter=%d paragraphs=%zu chapters=%zu\n",
           lm, dt, book.loadedChapter, book.paragraphs.size(), book.chapterFiles.size());
    ck(lm, "loadModel");
    ck((int)book.paragraphs.size() >= expectMin, "body has paragraphs");
    bool realText = false;
    for (auto &p : book.paragraphs) for (auto &s : p.spans)
        if (s.text.size() >= 8) { realText = true; break; }
    ck(realText, "body has real text spans");
    delete ar;
}

int main() {
    setlocale(LC_ALL, "");
    test(L"samples/工作、消费主义和新穷人 = Work, Consumerism and the New Poor ([英] 齐格蒙特・鲍曼 (Zygmunt Bauman) 著  郭楠 译) (z-library.sk, 1lib.sk, z-lib.sk).epub", "工作消费主义(351KB)", 5);
    test(L"samples/哈利波特全集 (Rowling J.K., J.K.罗琳, 马爱农, 马爱新) (z-library.sk, 1lib.sk, z-lib.sk).epub", "哈利波特全集(29MB)", 5);
    printf("\nRESULT: %s (%d failures)\n", fails ? "FAILED" : "ALL PASSED", fails);
    return fails ? 1 : 0;
}
