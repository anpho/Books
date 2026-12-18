// Tcr.cpp - TCR 解码：真实 FBReader「!!8-Bit!!」字典格式，兼容 2 字节头 LZ77 变体
#include "Tcr.h"
#include "FormatCommon.h"

namespace rd {
namespace {

// FBReader TcrStream：9 字节魔数 + 256 个 (1 字节长度 + 数据) 字典项 + 索引字节流
AString decodeDictionary(const AString &b) {
    if (b.size() < 9 || ::memcmp(b.data(), "!!8-Bit!!", 9) != 0) return AString();
    size_t p = 9;
    AString dict[256];
    for (int i = 0; i < 256; ++i) {
        if (p >= b.size()) return AString();
        unsigned char len = (unsigned char)b[p++];
        if (len) {
            if (p + len > b.size()) return AString();
            dict[i] = b.substr(p, len);
            p += len;
        }
    }
    AString out;
    out.reserve(b.size() * 4);
    for (; p < b.size(); ++p) {
        const AString &entry = dict[(unsigned char)b[p]];
        if (!entry.empty()) out += entry;
    }
    return out;
}

// 任务书描述的变体：2 字节头 + 逐位标志流（0=字面量，1=2/4/8/16 位偏移与长度）
AString decodeLzVariant(const AString &b) {
    if (b.size() < 3) return AString();
    size_t p = 2;
    int bitPos = 0;
    auto readBits = [&](int cnt) -> int {
        unsigned v = 0;
        for (int k = 0; k < cnt; ++k) {
            if (p >= b.size()) return -1;
            v = (v << 1) | (((unsigned char)b[p] >> (7 - bitPos)) & 1u);
            if (++bitPos == 8) { bitPos = 0; ++p; }
        }
        return (int)v;
    };
    AString out;
    out.reserve(b.size() * 4);
    for (;;) {
        int flag = readBits(1);
        if (flag < 0) break;
        if (flag == 0) {
            int lit = readBits(8);
            if (lit < 0) break;
            out.push_back((char)(unsigned char)lit);
        } else {
            int mode = readBits(2);
            if (mode < 0) break;
            int ob = 4, lb = 4;
            if (mode == 1) { ob = 8; lb = 4; }
            else if (mode == 2) { ob = 12; lb = 8; }
            else if (mode == 3) { ob = 16; lb = 8; }
            int off = readBits(ob);
            if (off < 0) break;
            int len = readBits(lb);
            if (len < 0) break;
            ++len;
            if (off == 0 || (size_t)off > out.size()) continue;
            for (int k = 0; k < len && out.size() < 0x10000000; ++k) {
                size_t pos = out.size() >= 0x1000
                    ? out.size() - (size_t)off
                    : ((out.size() - (size_t)off) & 0x0FFF);
                if (pos >= out.size()) break;
                out.push_back(out[pos]);
            }
        }
    }
    return out;
}

bool build(const String &path, Book &book) {
    AString bytes;
    if (!fmt::readFileBytes(path, bytes)) return false;
    book.clear();
    book.path = path;
    book.title = BaseNameOf(path);

    AString raw = decodeDictionary(bytes);
    if (raw.empty()) raw = decodeLzVariant(bytes);
    String text = detectAndDecode(raw);

    std::vector<String> lines = fmt::splitLines(text);
    // FBReader 的 TCR 正文常为 PPL：每行一段；其余按空行分段
    bool ppl = !lines.empty() && ToLowerW(lines[0]).compare(0, 3, L"ppl") == 0;
    Paragraph cur;
    for (size_t i = ppl ? 1 : 0; i < lines.size(); ++i) {
        String t = lines[i];
        TrimW(t);
        if (t.empty()) { fmt::endPara(book, cur); continue; }
        if (ppl) {
            fmt::endPara(book, cur);
            fmt::addText(cur, t);
        } else {
            fmt::addText(cur, cur.empty() ? t : (L"\n" + t));
        }
    }
    fmt::endPara(book, cur);
    book.lazy = false;
    return true;
}

} // namespace

bool TcrFormat::accepts(const String &path) const {
    return EndsWithI(path, L".tcr");
}

bool TcrFormat::readMeta(const String &path, Archive *ar, Book &book) {
    (void)ar;
    return build(path, book);
}

bool TcrFormat::loadModel(const String &path, Archive *ar, Book &book) {
    (void)ar;
    if (!book.paragraphs.empty()) return true;
    return build(path, book);
}

} // namespace rd
