// Rtf.cpp - 手写极简 RTF 解析：跳过控制组，提取 \par 分段与 \b/\i 样式
#include "Rtf.h"
#include "FormatCommon.h"

namespace rd {
namespace {

bool skipDestination(const AString &w) {
    static const char *list[] = {
        "fonttbl", "colortbl", "stylesheet", "info", "pict", "header",
        "footer", "footnote", "annotation", "xmlnstbl", "listtable",
        "listoverridetable", "generator", "rsidtbl", "themedata",
        "latentstyles", "datastore", "shppict", "nonshppict", "objdata",
        "svb", "fldinst", "pnseclvl", "revtbl", 0
    };
    for (int i = 0; list[i]; ++i) if (w == list[i]) return true;
    return false;
}

bool build(const String &path, Book &book) {
    AString bytes;
    if (!fmt::readFileBytes(path, bytes)) return false;
    book.clear();
    book.path = path;

    struct State { bool bold = false, italic = false; int skip = 0; };
    std::vector<State> st(1);
    bool ignoreDest = false;
    int ucSkip = 1;
    UINT cp = 1252;
    AString run;
    Paragraph cur;

    auto style = [&]() -> SpanKind {
        bool b = st.back().bold, i = st.back().italic;
        if (b && i) return SpanKind::BoldItalic;
        if (b) return SpanKind::Bold;
        if (i) return SpanKind::Italic;
        return SpanKind::Regular;
    };
    auto flush = [&]() {
        if (run.empty()) return;
        if (!st.back().skip) fmt::addText(cur, CodePageToWide(run, cp), style());
        run.clear();
    };

    size_t i = 0, n = bytes.size();
    while (i < n) {
        char c = bytes[i];
        if (c == '{') {
            flush();
            st.push_back(st.back());
            if (ignoreDest) { st.back().skip = (int)st.size(); ignoreDest = false; }
            ++i;
            continue;
        }
        if (c == '}') {
            flush();
            if (st.size() > 1) st.pop_back();
            ++i;
            continue;
        }
        if (c == '\\') {
            flush();
            ++i;
            if (i >= n) break;
            if (bytes[i] == '*') { ignoreDest = true; ++i; continue; }
            if (bytes[i] == '\'') {
                if (i + 2 < n) {
                    auto hex = [](char h) -> int {
                        if (h >= '0' && h <= '9') return h - '0';
                        if (h >= 'a' && h <= 'f') return h - 'a' + 10;
                        if (h >= 'A' && h <= 'F') return h - 'A' + 10;
                        return 0;
                    };
                    AString one(1, (char)(hex(bytes[i + 1]) * 16 + hex(bytes[i + 2])));
                    if (!st.back().skip) fmt::addText(cur, CodePageToWide(one, cp), style());
                    i += 3;
                } else ++i;
                continue;
            }
            if (!std::isalpha((unsigned char)bytes[i])) {
                char lit = bytes[i++];
                if (!st.back().skip) {
                    if (lit == '~') fmt::addText(cur, L"\u00A0", style());
                    else fmt::addText(cur, String(1, (wchar_t)(unsigned char)lit), style());
                }
                continue;
            }
            AString w;
            while (i < n && std::isalpha((unsigned char)bytes[i])) w.push_back(bytes[i++]);
            int param = 0;
            bool hasParam = false;
            if (i < n && bytes[i] == '-') {
                hasParam = true; ++i;
                while (i < n && std::isdigit((unsigned char)bytes[i])) {
                    param = param * 10 + (bytes[i] - '0'); ++i;
                }
                param = -param;
            } else if (i < n && std::isdigit((unsigned char)bytes[i])) {
                hasParam = true;
                while (i < n && std::isdigit((unsigned char)bytes[i])) {
                    param = param * 10 + (bytes[i] - '0'); ++i;
                }
            }
            if (i < n && bytes[i] == ' ') ++i;
            if (st.back().skip) continue;
            if (w == "ansicpg") cp = (UINT)param;
            else if (w == "uc") ucSkip = param < 0 ? 0 : param;
            else if (w == "b") st.back().bold = !hasParam || param != 0;
            else if (w == "i") st.back().italic = !hasParam || param != 0;
            else if (w == "par" || w == "line") fmt::endPara(book, cur);
            else if (w == "tab") fmt::addText(cur, L"\t", style());
            else if (w == "u" && hasParam) {
                fmt::addText(cur, String(1, (wchar_t)(param < 0 ? param + 65536 : param)), style());
                int left = ucSkip;
                while (left-- > 0 && i < n) {
                    if (bytes[i] == '\\' && i + 1 < n && bytes[i + 1] == '\'') i += 4;
                    else if (bytes[i] == '\\') {
                        ++i;
                        if (i < n && std::isalpha((unsigned char)bytes[i])) {
                            while (i < n && std::isalpha((unsigned char)bytes[i])) ++i;
                            while (i < n && (bytes[i] == '-' || std::isdigit((unsigned char)bytes[i]))) ++i;
                            if (i < n && bytes[i] == ' ') ++i;
                        } else if (i < n) ++i;
                    } else ++i;
                }
            } else if (skipDestination(w)) ignoreDest = true;
            continue;
        }
        if (c == '\r' || c == '\n') { flush(); ++i; continue; }
        if (st.back().skip) { ++i; continue; }
        if (c == '\t') { flush(); fmt::addText(cur, L"\t", style()); ++i; continue; }
        run.push_back(c);
        ++i;
    }
    flush();
    fmt::endPara(book, cur);
    book.title = BaseNameOf(path);
    book.lazy = false;
    return true;
}

} // namespace

bool RtfFormat::accepts(const String &path) const {
    return EndsWithI(path, L".rtf");
}

bool RtfFormat::readMeta(const String &path, Archive *ar, Book &book) {
    (void)ar;
    return build(path, book);
}

bool RtfFormat::loadModel(const String &path, Archive *ar, Book &book) {
    (void)ar;
    if (!book.paragraphs.empty()) return true;
    return build(path, book);
}

} // namespace rd
