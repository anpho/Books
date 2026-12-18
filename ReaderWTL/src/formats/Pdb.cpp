// Pdb.cpp - PDB 记录表解析、PalmDoc 解压、HTML 标签剥离后按段落填充
#include "Pdb.h"
#include "FormatCommon.h"

namespace rd {
namespace {

// 标准 PalmDOC token 解压（FBReader DocDecompressor 同款）
AString palmDocTokens(const AString &src, size_t maxOut) {
    static const unsigned char CODE[256] = {
        0,1,1,1, 1,1,1,1, 1,0,0,0, 0,0,0,0,
        0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,
        0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,
        0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,
        0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,
        0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,
        0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,
        0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0,
        3,3,3,3, 3,3,3,3, 3,3,3,3, 3,3,3,3,
        3,3,3,3, 3,3,3,3, 3,3,3,3, 3,3,3,3,
        3,3,3,3, 3,3,3,3, 3,3,3,3, 3,3,3,3,
        3,3,3,3, 3,3,3,3, 3,3,3,3, 3,3,3,3,
        2,2,2,2, 2,2,2,2, 2,2,2,2, 2,2,2,2,
        2,2,2,2, 2,2,2,2, 2,2,2,2, 2,2,2,2,
        2,2,2,2, 2,2,2,2, 2,2,2,2, 2,2,2,2,
        2,2,2,2, 2,2,2,2, 2,2,2,2, 2,2,2,2
    };
    AString out;
    out.reserve(maxOut < 4194304 ? maxOut : 4194304);
    size_t i = 0;
    while (i < src.size() && out.size() < maxOut) {
        unsigned char t = (unsigned char)src[i++];
        switch (CODE[t]) {
        case 0:
            out.push_back((char)t);
            break;
        case 1: {
            if (i + t > src.size()) return out;
            size_t n = std::min<size_t>(t, maxOut - out.size());
            out.append(src, i, n);
            i += t;
            break;
        }
        case 2:
            out.push_back(' ');
            if (out.size() < maxOut) out.push_back((char)(t ^ 0x80));
            break;
        case 3: {
            if (i >= src.size()) return out;
            unsigned n = (unsigned)t * 256u + (unsigned char)src[i++];
            size_t len = (n & 7) + 3;
            size_t shift = (n & 0x3FFF) / 8;
            if (shift == 0 || shift > out.size()) break;
            size_t at = out.size() - shift;
            for (size_t k = 0; k < len && out.size() < maxOut; ++k)
                out.push_back(out[at + k]);
            break;
        }
        }
    }
    return out;
}

// 任务书描述的标志位变体：每 8 个标志位，0=字面量，1=2 字节回退引用
AString palmDocFlags(const AString &src, size_t maxOut) {
    AString out;
    out.reserve(maxOut < 4194304 ? maxOut : 4194304);
    size_t i = 0;
    while (i < src.size() && out.size() < maxOut) {
        unsigned char flags = (unsigned char)src[i++];
        for (int bit = 0; bit < 8 && i < src.size() && out.size() < maxOut; ++bit) {
            if (!(flags & (1u << bit))) {
                out.push_back(src[i++]);
                continue;
            }
            if (i + 1 >= src.size()) return out;
            unsigned char a = (unsigned char)src[i++];
            unsigned char b = (unsigned char)src[i++];
            size_t off = ((size_t)(a & 0xF0) >> 4) | ((size_t)b << 4);
            size_t len = (size_t)(a & 0x0F) + 3; // 标准 PalmDOC 为 +3（简述中的 +1 为简化）
            if (off == 0 || off > out.size()) continue;
            size_t at = out.size() - off;
            for (size_t k = 0; k < len && out.size() < maxOut; ++k)
                out.push_back(out[at + k]);
        }
    }
    return out;
}

double textRatio(const AString &s) {
    if (s.empty()) return 0.0;
    size_t good = 0;
    for (unsigned char c : s) {
        if (c == 9 || c == 10 || c == 13 || (c >= 32 && c < 127) || c >= 0xA1) ++good;
    }
    return (double)good / (double)s.size();
}

bool build(const String &path, Book &book) {
    AString b;
    if (!fmt::readFileBytes(path, b) || b.size() < 78 + 8) return false;
    book.clear();
    book.path = path;

    AString type = b.substr(60, 4), creator = b.substr(64, 4);
    if (!((type == "TEXT" && (creator == "REAd" || creator == "MOBI")) ||
          (type == "BOOK" && creator == "MOBI"))) return false;

    unsigned short nrec = (unsigned short)fmt::be16(b, 76);
    if (nrec < 2 || 78 + 8 * (size_t)nrec > b.size()) return false;
    std::vector<size_t> offs(nrec);
    for (unsigned i = 0; i < nrec; ++i) {
        offs[i] = (size_t)fmt::be32(b, 78 + 8 * i);
        if (offs[i] > b.size()) return false;
    }
    if (offs[0] + 16 > b.size()) return false;

    AString rec0 = b.substr(offs[0], std::min<size_t>(16, b.size() - offs[0]));
    unsigned comp = fmt::le16(rec0, 0);
    size_t textLen = (size_t)fmt::be32(rec0, 4);
    unsigned short textRecords = (unsigned short)fmt::be16(rec0, 8);
    unsigned short encrypt = fmt::le16(rec0, 14);
    if (encrypt != 0) return false; // 加密 MOBI 不支持
    if (comp != 1 && comp != 2) return false; // Huff/CDIC 不支持

    AString text;
    size_t last = textRecords < nrec ? textRecords : nrec;
    for (unsigned i = 1; i < last; ++i) {
        size_t e = (i + 1 < nrec) ? offs[i + 1] : b.size();
        if (e <= offs[i]) continue;
        AString rec = b.substr(offs[i], e - offs[i]);
        text += (comp == 1) ? rec : palmDocTokens(rec, 1 << 28);
    }
    if (comp == 2) {
        // 在少数非标准文件上尝试标志位变体，按“可打印率”择优
        AString flagText;
        for (unsigned i = 1; i < last; ++i) {
            size_t e = (i + 1 < nrec) ? offs[i + 1] : b.size();
            if (e <= offs[i]) continue;
            flagText += palmDocFlags(b.substr(offs[i], e - offs[i]), 1 << 28);
        }
        if (!flagText.empty() && textRatio(flagText) > textRatio(text) + 0.02)
            text.swap(flagText);
    }
    if (textLen > 0 && text.size() > textLen) text.resize(textLen);
    if (text.empty()) return false;

    String html = detectAndDecode(text);
    String title;
    fmt::htmlToBook(html, book, &title);
    if (title.empty()) {
        AString name = b.substr(0, 32);
        size_t z = name.find('\0');
        if (z != AString::npos) name.resize(z);
        TrimA(name);
        title = DecodeBytes(name, 1252);
    }
    book.title = title;
    book.lazy = false;
    return true;
}

} // namespace

bool PdbFormat::accepts(const String &path) const {
    return EndsWithI(path, L".pdb") || EndsWithI(path, L".prc") ||
           EndsWithI(path, L".mobi");
}

bool PdbFormat::readMeta(const String &path, Archive *ar, Book &book) {
    (void)ar;
    return build(path, book);
}

bool PdbFormat::loadModel(const String &path, Archive *ar, Book &book) {
    (void)ar;
    if (!book.paragraphs.empty()) return true;
    return build(path, book);
}

} // namespace rd
