// toc_test.cpp - 验证 TOC 语义分离：chapter 恒定、多级 level、同项多次跳转稳定
#include "../src/core/Common.h"
#include "../src/archive/Archive.h"
#include "../src/formats/Epub.h"
#include <cstdio>
#include <clocale>

using namespace rd;
static int fails = 0;
static void ck(bool ok, const char *what) { printf("  [%s] %s\n", ok?"OK":"FAIL", what); if(!ok) ++fails; }

int main() {
    setlocale(LC_ALL, "");
    const wchar_t *path = L"samples/哈利波特全集 (Rowling J.K., J.K.罗琳, 马爱农, 马爱新) (z-library.sk, 1lib.sk, z-lib.sk).epub";
    EpubFormat f;
    Book book; book.path = path;
    Archive *ar = openArchive(path);
    ck(ar != nullptr, "openArchive");
    if (!ar) return 1;
    ck(f.readMeta(path, ar, book), "readMeta");
    printf("  toc items=%zu, chapters=%zu\n", book.toc.size(), book.chapterFiles.size());

    // 检查 TOC 字段：chapter 应在 [0, chapters), level >= 0
    bool chapterOk = true, levelOk = true;
    int maxLevel = 0;
    for (size_t i = 0; i < book.toc.size(); ++i) {
        if (book.toc[i].chapter < 0 || book.toc[i].chapter >= (int)book.chapterFiles.size()) chapterOk = false;
        if (book.toc[i].level < 0) levelOk = false;
        if (book.toc[i].level > maxLevel) maxLevel = book.toc[i].level;
    }
    ck(chapterOk, "all TOC chapter in range");
    ck(levelOk, "all TOC level >= 0");
    printf("  max TOC level=%d (hierarchy depth)\n", maxLevel);

    // 稳定性测试：选一个指向非首章的 TOC 项，模拟点击 3 次，看 chapter+paragraph 是否一致
    size_t pick = 0;
    for (size_t i = 0; i < book.toc.size(); ++i) {
        if (book.toc[i].chapter > 1) { pick = i; break; }
    }
    printf("  pick TOC[%zu] title_utf8bytes=%zu chapter=%d level=%d\n",
           pick, WideToUtf8(book.toc[pick].title).size(), book.toc[pick].chapter, book.toc[pick].level);

    int chapters[3], paras[3];
    for (int k = 0; k < 3; ++k) {
        // 每次都新建 Book 走完整流程（模拟反复点击同一目录项）
        Book b2; b2.path = path;
        f.readMeta(path, ar, b2);
        int target = b2.toc[pick].chapter;
        b2.loadedChapter = target;
        f.loadModel(path, ar, b2);
        chapters[k] = target;
        paras[k] = (int)b2.toc[pick].paragraph;
        printf("    click#%d: chapter=%d paragraph=%d\n", k+1, chapters[k], paras[k]);
    }
    ck(chapters[0]==chapters[1] && chapters[1]==chapters[2], "same chapter on repeated clicks");
    ck(paras[0]==paras[1] && paras[1]==paras[2], "same paragraph on repeated clicks");

    delete ar;
    printf("\nRESULT: %s (%d failures)\n", fails?"FAILED":"ALL PASSED", fails);
    return fails?1:0;
}
