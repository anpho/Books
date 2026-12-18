// SystemFmt.cpp - PDF/CHM 系统关联打开（不内嵌 PDF/LZX 解析器，减小 exe 体积）
#include "SystemFmt.h"
#include <shellapi.h>   // ShellExecuteW

namespace rd {

bool shellOpen(const String &path) {
    HINSTANCE r = ::ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return (INT_PTR)r > 32;
}

bool PdfFormat::accepts(const String &path) const { return EndsWithI(path, L".pdf"); }
bool PdfFormat::readMeta(const String &path, Archive *, Book &book) {
    book.title = BaseNameOf(path);
    return true;
}
bool PdfFormat::loadModel(const String &path, Archive *, Book &book) {
    shellOpen(path);
    Paragraph p; Span s; s.kind = SpanKind::Regular;
    s.text = L"已调用系统默认程序打开 PDF：" + FileNameOf(path);
    p.spans.push_back(s); book.paragraphs.push_back(p);
    return true;
}

bool ChmFormat::accepts(const String &path) const { return EndsWithI(path, L".chm"); }
bool ChmFormat::readMeta(const String &path, Archive *, Book &book) {
    book.title = BaseNameOf(path); return true;
}
bool ChmFormat::loadModel(const String &path, Archive *, Book &book) {
    shellOpen(path);
    Paragraph p; Span s; s.kind = SpanKind::Regular;
    s.text = L"已调用系统 hh.exe 打开 CHM：" + FileNameOf(path);
    p.spans.push_back(s); book.paragraphs.push_back(p);
    return true;
}

} // namespace rd
