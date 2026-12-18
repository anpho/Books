// ReaderView.h - 阅读视图：GDI 段落排版 + 滚动/翻页/链接命中。零第三方依赖。
#pragma once
#include <atlbase.h>
#include <atlwin.h>
#include <functional>
#include <map>
#include <gdiplus.h>
#pragma comment(lib, "gdiplus.lib")   // GDI+ 由系统 gdiplus.dll 提供，动态链接不增加静态体积
#pragma comment(lib, "ole32.lib")     // CreateStreamOnHGlobal 所需系统库
#include "../core/Settings.h"
#include "../model/TextModel.h"

namespace rd {

struct LaidSpan {
    String   text;
    SpanKind kind;
    COLORREF color;
    String   href;     // SpanKind::Link 的目标，供点击命中后回调
    int      x;
    int      width;
    HFONT    font;     // 指向 m_fonts 缓存中的句柄，不单独释放
    int      fontHeight = 0; // 该 span 字体的 TEXTMETRIC 行高（用于计算整行高度）
    int      imgW = 0, imgH = 0; // SpanKind::Image 的显示尺寸（排版时确定）
};
struct LaidLine {
    int y, height;
    std::vector<LaidSpan> spans;
};

// 字体缓存键：字号 + 粗 + 斜
struct FontKey {
    int size; bool bold, italic;
    bool operator<(const FontKey &o) const {
        if (size != o.size) return size < o.size;
        if (bold != o.bold) return bold < o.bold;
        return italic < o.italic;
    }
};

class ReaderView : public CWindowImpl<ReaderView> {
public:
    DECLARE_WND_CLASS_EX(L"ReaderWTL.View", CS_HREDRAW | CS_VREDRAW, COLOR_WINDOW)

    ReaderView() : m_book(nullptr), m_scrollY(0), m_lineHeight(0), m_totalHeight(0),
                   m_baseSize(20), m_pageReady(false), m_dc(nullptr) {}

    ~ReaderView() { clearFonts(); clearImageCache(); }

    // 命中正文链接时回调；MainFrame 负责外部浏览器或 EPUB 内链跳转。
    std::function<void(const String &)> onLinkClick;

    BEGIN_MSG_MAP(ReaderView)
        MESSAGE_HANDLER(WM_CREATE,   OnCreate)
        MESSAGE_HANDLER(WM_DESTROY,  OnDestroy)
        MESSAGE_HANDLER(WM_PAINT,    OnPaint)
        MESSAGE_HANDLER(WM_ERASEBKGND, OnEraseBkgnd)
        MESSAGE_HANDLER(WM_SIZE,     OnSize)
        MESSAGE_HANDLER(WM_KEYDOWN,  OnKeyDown)
        MESSAGE_HANDLER(WM_MOUSEWHEEL, OnMouseWheel)
        MESSAGE_HANDLER(WM_LBUTTONDOWN, OnLButtonDown)
        MESSAGE_HANDLER(WM_RBUTTONDOWN, OnRButtonDown)
    END_MSG_MAP()

    void setBook(Book *b) { clearImageCache(); m_book = b; m_scrollY = 0; relayout(); }
    Book *book() const { return m_book; }

    bool pageDown() {
        RECT rc; GetClientRect(&rc);
        int page = max(1, rc.bottom - rc.top);
        int maxY = max(0, m_totalHeight - page);
        m_scrollY = min(maxY, m_scrollY + page - m_lineHeight);
        Invalidate(FALSE);
        return m_scrollY >= maxY;
    }
    bool pageUp() {
        RECT rc; GetClientRect(&rc);
        m_scrollY = max(0, m_scrollY - (rc.bottom - rc.top) + m_lineHeight);
        Invalidate(FALSE);
        return m_scrollY <= 0;
    }
    void goTop() { m_scrollY = 0; Invalidate(FALSE); }
    void gotoParagraph(size_t idx) {
        auto it = m_paraY.find(idx);
        if (it != m_paraY.end()) { m_scrollY = max(0, it->second - m_lineHeight); Invalidate(FALSE); }
    }

    void relayout() {
        if (!m_hWnd || !m_book) return;
        Settings &s = Settings::instance();
        RECT rc; GetClientRect(&rc);
        int width = rc.right - rc.left, height = rc.bottom - rc.top;
        if (width <= 0 || height <= 0) return;

        clearFonts();
        m_baseSize = max(8, s.getInt(L"Style/fontSize"));
        COLORREF textColor = s.getColor(L"Colors/Text");
        COLORREF linkColor = s.getColor(L"Colors/Hyperlink");

        String fam = s.getString(L"Style/fontFamily");
        if (fam.empty()) fam = L"Segoe UI";
        wcscpy_s(m_face, fam.c_str());

        HDC dc = GetDC();
        m_dc = dc;
        HFONT baseFont = font(FontKey{m_baseSize, false, false});
        HFONT oldFont = (HFONT)::SelectObject(dc, baseFont);
        TEXTMETRICW tm = {};
        ::GetTextMetricsW(dc, &tm);
        m_lineHeight = tm.tmHeight + tm.tmExternalLeading;
        int pct = s.getInt(L"Style/lineSpacingPercent");
        if (pct < 80) pct = (int)(s.getDouble(L"Style/lineSpacing") * 100);
        if (pct < 80) pct = 100;
        m_lineHeight = max(8, m_lineHeight * pct / 100);

        int lm = s.getInt(L"Options/LeftMargin") * 4;
        int rm = s.getInt(L"Options/RightMargin") * 4;
        int contentW = max(40, width - lm - rm);

        m_lines.clear();
        m_paraY.clear();
        int y = s.getInt(L"Options/TopMargin") * 4;

        for (size_t pi = 0; pi < m_book->paragraphs.size(); ++pi) {
            const Paragraph &p = m_book->paragraphs[pi];
            if (p.spaceBefore) y += m_lineHeight * p.spaceBefore / 100;
            m_paraY[pi] = y;

            struct G { String text; HFONT f; COLORREF c; SpanKind k; String href; int w; int fh; };
            std::vector<G> glyphs;
            for (const Span &sp : p.spans) {
                FontKey fk = keyFor(sp);
                HFONT f = font(fk);
                ::SelectObject(dc, f);
                // 量出该字号的实际行高，供整行取最大值用（标题字号会超过基准行高）
                TEXTMETRICW stm = {};
                ::GetTextMetricsW(dc, &stm);
                int fh = stm.tmHeight + stm.tmExternalLeading;
                int w = 0;
                if (!sp.text.empty() && sp.kind != SpanKind::Image) {
                    SIZE sz = {0,0};
                    ::GetTextExtentPoint32W(dc, sp.text.c_str(), (int)sp.text.size(), &sz);
                    w = sz.cx;
                }
                COLORREF c = sp.color != 0xFFFFFFFF ? sp.color :
                             (sp.kind == SpanKind::Link ? linkColor : textColor);
                glyphs.push_back({sp.text, f, c, sp.kind, sp.href, w, fh});
            }

            LaidLine line; line.y = y; line.height = m_lineHeight;
            int cx = 0;
            int lineMaxFH = 0;  // 本行所有 span 的最大字号行高
            // 按本行最大字号折算实际行高再落行，避免大字号标题字形压到下一行
            auto flushLine = [&]() {
                if (line.spans.empty()) return;
                line.height = max(m_lineHeight, lineMaxFH * pct / 100);
                m_lines.push_back(line);
                y += line.height;
                line = LaidLine(); line.y = y; line.height = m_lineHeight;
                lineMaxFH = 0; cx = 0;
            };

            for (const G &g : glyphs) {
                lineMaxFH = max(lineMaxFH, g.fh);

                if (g.k == SpanKind::Image) {
                    // 图片独占一行：前后强制换行，不参与文本折行
                    flushLine();
                    int imgW = min(contentW, 300);
                    int imgH = imgW * 6 / 10;   // 原图尺寸未知时按 0.6 倍宽留白
                    Gdiplus::Bitmap *bmp = bitmapFor(g.text);
                    if (bmp && bmp->GetWidth() > 0) {
                        // 已知原始宽高比时按原图比例计算显示高度
                        imgH = max(1, (int)((UINT64)imgW * bmp->GetHeight() / bmp->GetWidth()));
                    }
                    LaidLine imgLine;
                    imgLine.y = y; imgLine.height = imgH;
                    LaidSpan ls;
                    ls.text = g.text; ls.kind = SpanKind::Image; ls.color = g.c;
                    ls.href.clear(); ls.x = lm; ls.width = imgW; ls.font = g.f;
                    ls.fontHeight = g.fh; ls.imgW = imgW; ls.imgH = imgH;
                    imgLine.spans.push_back(ls);
                    m_lines.push_back(imgLine);
                    y += imgH;
                    // 图片后重新起一行，m_paraY 仍指向段落最开始的 y
                    line = LaidLine(); line.y = y; line.height = m_lineHeight;
                    lineMaxFH = 0; cx = 0;
                    continue;
                }

                if (g.text.empty()) {
                    // 纯宽度占位（如固定空格）
                    cx += g.w;
                    continue;
                }
                ::SelectObject(dc, g.f);  // 逐字符量宽时确保使用当前 span 的字体
                for (size_t i = 0; i < g.text.size(); ++i) {
                    wchar_t ch = g.text[i];
                    SIZE sz = {0,0};
                    ::GetTextExtentPoint32W(dc, &ch, 1, &sz);
                    if (cx + sz.cx > contentW && cx > 0) flushLine();
                    if (!line.spans.empty() && line.spans.back().font == g.f &&
                        line.spans.back().color == g.c && line.spans.back().kind == g.k &&
                        line.spans.back().href == g.href) {
                        line.spans.back().text.push_back(ch);
                        line.spans.back().width += sz.cx;
                    } else {
                        LaidSpan ls;
                        ls.text.assign(1, ch); ls.kind = g.k; ls.color = g.c; ls.href = g.href;
                        ls.x = lm + cx; ls.width = sz.cx; ls.font = g.f; ls.fontHeight = g.fh;
                        line.spans.push_back(ls);
                    }
                    cx += sz.cx;
                }
            }
            flushLine();
            if (p.spaceAfter) y += m_lineHeight * p.spaceAfter / 100;
        }
        ::SelectObject(dc, oldFont);
        ::ReleaseDC(m_hWnd, dc);
        m_dc = nullptr;
        m_totalHeight = y + s.getInt(L"Options/BottomMargin") * 4;
        m_pageReady = true;
        Invalidate(FALSE);
    }

private:
    // GDI+ 只需 startup 一次；函数内静态对象在进程退出时自动 shutdown
    struct GdiplusGuard {
        ULONG_PTR token;
        GdiplusGuard() : token(0) {
            Gdiplus::GdiplusStartupInput input;
            Gdiplus::GdiplusStartup(&token, &input, nullptr);
        }
        ~GdiplusGuard() { if (token) Gdiplus::GdiplusShutdown(token); }
    };
    static GdiplusGuard &gdiplus() { static GdiplusGuard guard; return guard; }

    // 图片解码缓存：按 id 缓存 GDI+ Bitmap*；解码失败不缓存，便于懒加载后重试
    Gdiplus::Bitmap *bitmapFor(const String &id) {
        if (id.empty() || !m_book) return nullptr;
        auto cached = m_imageCache.find(id);
        if (cached != m_imageCache.end()) return cached->second;
        auto it = m_book->images.find(id);
        if (it == m_book->images.end() || it->second.data.empty()) return nullptr;
        const Bytes &data = it->second.data;
        HGLOBAL hGlobal = ::GlobalAlloc(GMEM_MOVEABLE, data.size());
        if (!hGlobal) return nullptr;
        void *p = ::GlobalLock(hGlobal);
        if (!p) { ::GlobalFree(hGlobal); return nullptr; }
        memcpy(p, data.data(), data.size());
        ::GlobalUnlock(hGlobal);
        IStream *stream = nullptr;
        if (FAILED(::CreateStreamOnHGlobal(hGlobal, TRUE, &stream))) {
            ::GlobalFree(hGlobal);
            return nullptr;
        }
        gdiplus();  // 确保 GDI+ 运行时先于任何 GDI+ 对象启动
        Gdiplus::Bitmap *bmp = new Gdiplus::Bitmap(stream, TRUE);
        stream->Release();
        if (bmp->GetLastStatus() != Gdiplus::Ok) { delete bmp; return nullptr; }
        m_imageCache[id] = bmp;
        return bmp;
    }
    void clearImageCache() {
        for (auto &kv : m_imageCache) delete kv.second;
        m_imageCache.clear();
    }

    // 客户区坐标 -> 行内链接。绘制时 y = line.y - m_scrollY，
    // 因此命中判定用 screenY + m_scrollY 还原到排版坐标。
    bool hitTestLink(int x, int y, String &hrefOut) const {
        int docY = y + m_scrollY;
        for (const LaidLine &line : m_lines) {
            if (docY < line.y || docY > line.y + line.height) continue;
            for (const LaidSpan &ls : line.spans) {
                if (ls.kind == SpanKind::Link && !ls.href.empty() &&
                    x >= ls.x && x < ls.x + ls.width) {
                    hrefOut = ls.href;
                    return true;
                }
            }
        }
        return false;
    }

    FontKey keyFor(const Span &sp) const {
        bool bold = sp.kind == SpanKind::Bold || sp.kind == SpanKind::BoldItalic ||
                    sp.kind == SpanKind::Title || sp.kind == SpanKind::Section || sp.kind == SpanKind::Subtitle;
        bool ital = sp.kind == SpanKind::Italic || sp.kind == SpanKind::BoldItalic || sp.kind == SpanKind::Emphasis;
        int sz = m_baseSize + sp.fontSizeDelta +
                 (sp.kind == SpanKind::Title ? 8 : 0) +
                 (sp.kind == SpanKind::Section ? 4 : 0) +
                 (sp.kind == SpanKind::Subtitle ? 2 : 0);
        return FontKey{sz, bold, ital};
    }
    HFONT font(const FontKey &k) {
        auto it = m_fonts.find(k);
        if (it != m_fonts.end()) return it->second;
        LOGFONTW lf = {};
        wcscpy_s(lf.lfFaceName, m_face);
        lf.lfHeight = -k.size;
        lf.lfQuality = CLEARTYPE_QUALITY;
        lf.lfWeight = k.bold ? FW_BOLD : FW_NORMAL;
        lf.lfItalic = k.italic ? TRUE : FALSE;
        HFONT f = ::CreateFontIndirectW(&lf);
        m_fonts[k] = f;
        return f;
    }
    void clearFonts() {
        for (auto &kv : m_fonts) if (kv.second) ::DeleteObject(kv.second);
        m_fonts.clear();
    }

    LRESULT OnCreate(UINT, WPARAM, LPARAM, BOOL &) { Settings::instance().load(); return 0; }
    LRESULT OnDestroy(UINT, WPARAM, LPARAM, BOOL &b) { clearFonts(); clearImageCache(); b = FALSE; return 0; }
    LRESULT OnEraseBkgnd(UINT, WPARAM, LPARAM, BOOL &b) { b = TRUE; return TRUE; }
    LRESULT OnPaint(UINT, WPARAM, LPARAM, BOOL &) {
        if (!m_pageReady) relayout();
        CPaintDC dc(m_hWnd);
        Settings &s = Settings::instance();
        RECT rc; GetClientRect(&rc);
        COLORREF bg = s.getColor(L"Colors/Background");
        HBRUSH br = ::CreateSolidBrush(bg);
        ::FillRect(dc, &rc, br);
        ::DeleteObject(br);
        gdiplus();  // 确保图片绘制前 GDI+ 已初始化
        int y0 = m_scrollY;
        for (const LaidLine &line : m_lines) {
            int y = line.y - y0;
            if (y + line.height < 0) continue;
            if (y > rc.bottom) break;
            for (const LaidSpan &ls : line.spans) {
                if (ls.kind == SpanKind::Image) {
                    // 系统 GDI+ 解码并绘制；data 为空时 bitmapFor 返回空，留白不崩
                    Gdiplus::Bitmap *bmp = bitmapFor(ls.text);
                    if (bmp && ls.imgW > 0 && ls.imgH > 0) {
                        Gdiplus::Graphics gfx(dc);
                        gfx.DrawImage(bmp, ls.x, y, ls.imgW, ls.imgH);
                    }
                    continue;   // 图片 span 不按文本绘制
                }
                HFONT old = (HFONT)::SelectObject(dc, ls.font);
                ::SetTextColor(dc, ls.color);
                ::SetBkMode(dc, TRANSPARENT);
                ::TextOutW(dc, ls.x, y, ls.text.c_str(), (int)ls.text.size());
                ::SelectObject(dc, old);
            }
        }
        if (s.getBool(L"Indicator/PositionText") && m_totalHeight > 0) {
            int pct = m_scrollY * 100 / m_totalHeight;
            String txt = L"  " + std::to_wstring(pct) + L"%";
            ::SetTextColor(dc, s.getColor(L"Indicator/Color"));
            ::SetBkMode(dc, TRANSPARENT);
            ::TextOutW(dc, rc.right - 80, rc.bottom - 24, txt.c_str(), (int)txt.size());
        }
        return 0;
    }
    LRESULT OnSize(UINT, WPARAM, LPARAM, BOOL &b) { relayout(); b = FALSE; return 0; }
    LRESULT OnKeyDown(UINT, WPARAM wp, LPARAM, BOOL &bHandled) {
        switch (wp) {
        case VK_PRIOR: pageUp(); bHandled = TRUE; break;
        case VK_NEXT:  pageDown(); bHandled = TRUE; break;
        case VK_HOME:  goTop(); bHandled = TRUE; break;
        case VK_UP:    m_scrollY = max(0, m_scrollY - m_lineHeight); Invalidate(FALSE); bHandled = TRUE; break;
        case VK_DOWN:  m_scrollY += m_lineHeight; Invalidate(FALSE); bHandled = TRUE; break;
        }
        return 0;
    }
    LRESULT OnMouseWheel(UINT, WPARAM wp, LPARAM, BOOL &bHandled) {
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        m_scrollY = max(0, m_scrollY - delta / 3);
        Invalidate(FALSE); bHandled = TRUE; return 0;
    }
    LRESULT OnLButtonDown(UINT, WPARAM, LPARAM lParam, BOOL &bHandled) {
        int x = GET_X_LPARAM(lParam);
        int y = GET_Y_LPARAM(lParam);
        String href;
        if (hitTestLink(x, y, href)) {
            if (onLinkClick) onLinkClick(href);
            bHandled = TRUE; return 0;   // 命中链接时不再翻页
        }
        RECT rc; GetClientRect(&rc);
        if (x > rc.right * 2 / 3) pageDown();
        else if (x < rc.right / 3) pageUp();
        bHandled = TRUE; return 0;
    }
    LRESULT OnRButtonDown(UINT, WPARAM, LPARAM lParam, BOOL &bHandled) {
        // 右键命中链接同样触发回调；未命中时不弹菜单，仅吞掉消息。
        String href;
        if (hitTestLink(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), href) && onLinkClick)
            onLinkClick(href);
        bHandled = TRUE; return 0;
    }

    Book *m_book;
    int m_scrollY, m_totalHeight, m_lineHeight, m_baseSize;
    bool m_pageReady;
    wchar_t m_face[64];
    HDC m_dc;
    std::map<FontKey, HFONT> m_fonts;
    std::map<String, Gdiplus::Bitmap *> m_imageCache; // 图片解码缓存，按 id 索引
    std::vector<LaidLine> m_lines;
    std::map<size_t, int> m_paraY;
};

} // namespace rd
