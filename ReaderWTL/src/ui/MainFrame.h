// MainFrame.h - WTL 主框架：原生菜单/目录树/状态栏，串联格式插件、目录跳转与阅读视图
#pragma once
#include <vector>
#include <atlbase.h>
#include <atlapp.h>
#include <atlwin.h>
#include <atlframe.h>
#include <atlctrls.h>
#include <atldlgs.h>
#include <atlctrlx.h>
#include "../res/resource.h"
#include "../core/Settings.h"
#include "../core/Common.h"
#include "../archive/Archive.h"
#include "../formats/IFormat.h"
#include "../formats/Epub.h"
#include "../formats/Txt.h"
#include "../formats/Fb2.h"
#include "../formats/Html.h"
#include "../formats/Rtf.h"
#include "../formats/Tcr.h"
#include "../formats/Pdb.h"
#include "../formats/SystemFmt.h"
#include "ReaderView.h"
#include "SettingsDialog.h"

extern CAppModule _Module;

namespace rd {

class MainFrame : public CFrameWindowImpl<MainFrame>,
                  public CUpdateUI<MainFrame>,
                  public CMessageFilter, public CIdleHandler {
public:
    DECLARE_FRAME_WND_CLASS(NULL, IDR_MAINFRAME)

    ReaderView          m_view;
    CTreeViewCtrl       m_toc;
    CStatusBarCtrl      m_status;
    Book                m_book;
    // 与 m_book.toc 索引一一对应的树节点；目录只建一次，节点长期有效。
    std::vector<HTREEITEM> m_tocItems;
    // 建层级树时记录每层最后插入的节点，作为下一层的父节点。
    std::vector<HTREEITEM> m_tocLevelLast;
    // 定时器上次已同步选中的章；-2 为初值，保证首次进入触发一次选中。
    int                 m_lastSelectedChapter = -2;
    std::unique_ptr<Archive> m_archive;
    IFormat            *m_format = nullptr;
    bool                m_fullscreen = false;
    bool                m_tocVisible = true;
    WINDOWPLACEMENT     m_savedWP = {};

    BOOL PreTranslateMessage(MSG *pMsg) override {
        return CFrameWindowImpl<MainFrame>::PreTranslateMessage(pMsg);
    }
    BOOL OnIdle() override { UIUpdateToolBar(); return FALSE; }

    BEGIN_UPDATE_UI_MAP(MainFrame)
        UPDATE_ELEMENT(ID_VIEW_TOC, UPDUI_MENUPOPUP)
    END_UPDATE_UI_MAP()

    BEGIN_MSG_MAP(MainFrame)
        MESSAGE_HANDLER(WM_CREATE, OnCreate)
        MESSAGE_HANDLER(WM_DESTROY, OnDestroy)
        MESSAGE_HANDLER(WM_SIZE, OnSize)
        MESSAGE_HANDLER(WM_NOTIFY, OnNotify)
        MESSAGE_HANDLER(WM_TIMER, OnTimer)
        COMMAND_ID_HANDLER(ID_FILE_OPEN, OnFileOpen)
        COMMAND_ID_HANDLER(ID_FILE_CLOSE, OnFileClose)
        COMMAND_ID_HANDLER(ID_FILE_EXIT, OnFileExit)
        COMMAND_ID_HANDLER(ID_VIEW_TOC, OnToggleToc)
        COMMAND_ID_HANDLER(ID_VIEW_FULLSCREEN, OnFullscreen)
        COMMAND_ID_HANDLER(ID_VIEW_SETTINGS, OnSettings)
        COMMAND_ID_HANDLER(ID_NAV_NEXT, OnNext)
        COMMAND_ID_HANDLER(ID_NAV_PREV, OnPrev)
        COMMAND_ID_HANDLER(ID_NAV_NEXTCHAPTER, OnNextChapter)
        COMMAND_ID_HANDLER(ID_NAV_PREVCHAPTER, OnPrevChapter)
        COMMAND_ID_HANDLER(ID_HELP_ABOUT, OnAbout)
        CHAIN_MSG_MAP(CUpdateUI<MainFrame>)
        CHAIN_MSG_MAP(CFrameWindowImpl<MainFrame>)
    END_MSG_MAP()

    LRESULT OnCreate(UINT, WPARAM, LPARAM, BOOL &) {
        SetMenuLoad(IDR_MENU);
        m_hWndClient = m_view.Create(m_hWnd, rcDefault, nullptr,
            WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN);
        m_toc.Create(m_hWnd, rcDefault, nullptr,
            WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | WS_BORDER |
            TVS_LINESATROOT | TVS_HASLINES | TVS_HASBUTTONS, 0, IDC_TOC_TREE);
        m_status.Create(m_hWnd, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP, 0, IDC_STATUS);

        // 正文链接：左键/右键命中后由此统一分发（外部 URL 或 EPUB 内链）。
        m_view.onLinkClick = [this](const String &href) { onLinkClick(href); };

        registerFormats();
        Settings::instance().load();
        restoreWindow();
        UpdateLayout();
        ::RegisterHotKey(m_hWnd, 1, MOD_CONTROL, 'O');
        // 轮询当前章变化：翻页/切章后自动把目录选中项同步到所在章。
        SetTimer(1, 400, nullptr);
        return 0;
    }

    LRESULT OnDestroy(UINT, WPARAM, LPARAM, BOOL &b) {
        saveWindow();
        Settings::instance().save();
        ::UnregisterHotKey(m_hWnd, 1);
        KillTimer(1);
        b = FALSE; return 0;
    }

    void registerFormats() {
        FormatRegistry &r = FormatRegistry::instance();
        static EpubFormat epub; static TxtFormat txt; static Fb2Format fb2;
        static HtmlFormat html; static RtfFormat rtf; static TcrFormat tcr; static PdbFormat pdb;
        static PdfFormat pdf; static ChmFormat chm;
        r.registerFormat(&epub); r.registerFormat(&txt); r.registerFormat(&fb2);
        r.registerFormat(&html); r.registerFormat(&rtf); r.registerFormat(&tcr); r.registerFormat(&pdb);
        r.registerFormat(&pdf); r.registerFormat(&chm);
    }

    // WTL CFrameWindowImpl::OnReBarAutoSize 会调用 UpdateLayout(int)，
    // 派生类同名函数会隐藏基类版本，故提供带默认参数的兼容重载。
    void UpdateLayout(int = 0) {
        RECT rc; GetClientRect(&rc);
        int statusH = 22;
        int tocW = m_tocVisible ? 220 : 0;
        m_toc.SetWindowPos(nullptr, 0, 0, tocW, rc.bottom - rc.top - statusH, SWP_NOZORDER);
        m_view.SetWindowPos(nullptr, tocW, 0,
            max(1, rc.right - rc.left - tocW), max(1, rc.bottom - rc.top - statusH), SWP_NOZORDER);
        m_status.SetWindowPos(nullptr, 0, rc.bottom - rc.top - statusH, rc.right, statusH, SWP_NOZORDER);
        int parts[3] = { rc.right - 220, rc.right - 80, -1 };
        m_status.SetParts(3, parts);
        m_view.relayout();
    }
    LRESULT OnSize(UINT, WPARAM, LPARAM, BOOL &b) { UpdateLayout(); b = FALSE; return 0; }

    // 打开文件：pick -> readMeta -> loadModel，全同步；EPUB 只解析 OPF，保证秒开
    void openBook(const String &path) {
        IFormat *f = FormatRegistry::instance().pick(path);
        if (!f) {
            MessageBox(L"不支持的文件格式。\n支持：EPUB/TXT/FB2/HTML/RTF/TCR/PDB/MOBI", L"ReaderWTL", MB_ICONWARNING);
            return;
        }
        DWORD t0 = ::GetTickCount();
        m_book.clear();
        m_tocItems.clear();
        m_tocLevelLast.clear();
        m_lastSelectedChapter = -2; // 新书打开后强制定时器重新同步一次选中章
        m_book.path = path;
        m_archive.reset(openArchive(path));
        m_format = f;
        if (!f->readMeta(path, m_archive.get(), m_book)) {
            MessageBox(L"无法读取书籍信息。", L"ReaderWTL", MB_ICONERROR); return;
        }
        if (!f->loadModel(path, m_archive.get(), m_book)) {
            MessageBox(L"无法解析正文。", L"ReaderWTL", MB_ICONERROR); return;
        }
        m_view.setBook(&m_book);
        buildToc(); // 目录只在打开成功后构建一次；后续切章/翻页均不重建
        String title = m_book.title.empty() ? FileNameOf(path) : m_book.title;
        SetWindowTextW((title + L" - ReaderWTL").c_str());
        DWORD dt = ::GetTickCount() - t0;
        String st = L"已打开 · " + std::to_wstring(dt) + L" ms";
        m_status.SetText(0, st.c_str());
        m_status.SetText(1, (std::to_wstring(m_book.toc.size()) + L" 章节").c_str());
    }

    // 按 TocItem.level 建立层级树：第 L 层挂在最近一个 L-1 层节点下。
    // lParam 恒存 TOC 索引 i；m_tocItems[i] 保存对应 HTREEITEM 供选中态定位。
    void buildToc() {
        m_toc.DeleteAllItems();
        m_tocItems.assign(m_book.toc.size(), nullptr);
        m_tocLevelLast.clear();
        TVINSERTSTRUCTW ins = {};
        for (size_t i = 0; i < m_book.toc.size(); ++i) {
            const TocItem &t = m_book.toc[i];
            int lv = t.level < 0 ? 0 : t.level;
            if ((size_t)lv >= m_tocLevelLast.size())
                m_tocLevelLast.resize((size_t)lv + 1, nullptr);
            // 父节点是上一层最后一项；无则挂到根。
            HTREEITEM parent = (lv > 0 && m_tocLevelLast[lv - 1])
                                ? m_tocLevelLast[lv - 1] : TVI_ROOT;
            ins.item.mask = TVIF_TEXT | TVIF_PARAM;
            ins.item.pszText = (LPWSTR)t.title.c_str();
            ins.item.lParam = (LPARAM)i; // 存 TOC 索引，chapter/paragraph 语义稳定
            ins.hParent = parent; ins.hInsertAfter = TVI_LAST;
            HTREEITEM h = m_toc.InsertItem(&ins);
            m_tocItems[i] = h;
            m_tocLevelLast[lv] = h;
            // 更深层的"最后节点"已失效，清空避免后续错误挂载。
            for (size_t d = (size_t)lv + 1; d < m_tocLevelLast.size(); ++d)
                m_tocLevelLast[d] = nullptr;
        }
        // 默认展开全部层级的父节点，便于看到完整层级。
        for (size_t i = 0; i < m_tocItems.size(); ++i)
            if (m_tocItems[i]) m_toc.Expand(m_tocItems[i], TVE_EXPAND);
    }

    LRESULT OnNotify(UINT, WPARAM, LPARAM lParam, BOOL &b) {
        NMHDR *h = (NMHDR *)lParam;
        if (h->idFrom == IDC_TOC_TREE && h->code == NM_CLICK) {
            HTREEITEM sel = m_toc.GetSelectedItem();
            if (sel) navigateToToc((size_t)m_toc.GetItemData(sel));
        }
        b = FALSE; return 0;
    }

    // 翻页/切章后自动把目录选中项同步到"当前所在章"的首个目录项。
    // 用定时器轮询章号变化，避免改动 ReaderView 的私有滚动状态。
    LRESULT OnTimer(UINT, WPARAM id, LPARAM, BOOL &) {
        if (id != 1) return 0;
        if (m_lastSelectedChapter == m_book.loadedChapter) return 0;
        m_lastSelectedChapter = m_book.loadedChapter;
        for (size_t i = 0; i < m_book.toc.size() && i < m_tocItems.size(); ++i) {
            if (m_book.toc[i].chapter == m_book.loadedChapter && m_tocItems[i]) {
                m_toc.SelectItem(m_tocItems[i]);
                m_toc.EnsureVisible(m_tocItems[i]);
                break;
            }
        }
        return 0;
    }

    void updateChapterStatus() {
        int total = (int)m_book.chapterFiles.size();
        if (total < 1) total = 1;
        int cur = m_book.loadedChapter < 0 ? 1 : m_book.loadedChapter + 1;
        String st = L"第 " + std::to_wstring(cur) + L"/" + std::to_wstring(total) + L" 章";
        m_status.SetText(1, st.c_str());
    }

    bool loadChapter(int chapter) {
        if (!m_format || m_book.chapterFiles.empty()) return false;
        if (chapter < 0) chapter = 0;
        if (chapter >= (int)m_book.chapterFiles.size()) return false;
        int old = m_book.loadedChapter;
        m_book.loadedChapter = chapter;
        if (!m_format->loadModel(m_book.path, m_archive.get(), m_book)) {
            m_book.loadedChapter = old;
            return false;
        }
        m_view.setBook(&m_book);
        // 目录只在 openBook 构建一次；切章不再重建，保住层级与选中态。
        updateChapterStatus();
        return true;
    }

    // 稳定跳转：目录项的 chapter 恒定，paragraph 由所属章的 loadModel 计算。
    // 同一目录项点击 N 次得到相同章 + 段落，不再乱跳。
    void navigateToToc(size_t i) {
        if (!m_format || i >= m_book.toc.size()) return;
        TocItem t = m_book.toc[i];
        if (t.chapter < 0) t.chapter = 0;
        // 跨章：只 loadModel + setBook + 状态栏，不 buildToc。
        if (t.chapter != m_book.loadedChapter && !loadChapter(t.chapter)) return;
        // 跨章加载后 paragraph 由新章的 loadModel 重新算好，重新取一次。
        t = m_book.toc[i];
        m_view.gotoParagraph(t.paragraph);
        updateChapterStatus();
        // 目录点击直接选中该项，并同步基准，避免定时器把选中态改回章首。
        if (i < m_tocItems.size() && m_tocItems[i]) {
            m_toc.SelectItem(m_tocItems[i]);
            m_toc.EnsureVisible(m_tocItems[i]);
        }
        m_lastSelectedChapter = m_book.loadedChapter;
    }

    // 去掉锚点/查询并做百分号解码，统一为反斜杠路径；用于内链与 spine 匹配。
    static String normalizeLinkPath(String s) {
        size_t cut = s.find_first_of(L"#?");
        if (cut != String::npos) s.erase(cut);
        AString raw = WideToUtf8(s);
        AString dec;
        auto hexVal = [](unsigned char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        };
        for (size_t i = 0; i < raw.size(); ++i) {
            unsigned char c = (unsigned char)raw[i];
            if (c == '%' && i + 2 < raw.size()) {
                int hi = hexVal((unsigned char)raw[i + 1]);
                int lo = hexVal((unsigned char)raw[i + 2]);
                if (hi >= 0 && lo >= 0) {
                    dec.push_back((char)((hi << 4) | lo));
                    i += 2;
                    continue;
                }
            }
            dec.push_back((char)c);
        }
        String out = Utf8ToWide(dec);
        for (wchar_t &ch : out) if (ch == L'/') ch = L'\\';
        while (out.size() >= 2 && out[0] == L'.' && out[1] == L'\\') out.erase(0, 2);
        while (!out.empty() && out[0] == L'\\') out.erase(0, 1);
        return out;
    }

    static String fileNameOfPath(const String &p) {
        size_t s = p.find_last_of(L"\\/");
        return s == String::npos ? p : p.substr(s + 1);
    }

    void onLinkClick(const String &href) {
        if (href.empty()) return;
        if (StartsWithI(href, L"http://") || StartsWithI(href, L"https://") ||
            StartsWithI(href, L"mailto:")) {
            HINSTANCE r = ::ShellExecuteW(NULL, L"open", href.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            if ((INT_PTR)r <= 32) m_status.SetText(0, L"无法打开链接");
            return;
        }
        if (!m_format || m_book.chapterFiles.empty()) return;
        String target = normalizeLinkPath(href);
        if (target.empty()) return;
        String file = fileNameOfPath(target);

        int idx = -1;
        for (size_t i = 0; i < m_book.chapterFiles.size(); ++i) {
            String c = normalizeLinkPath(m_book.chapterFiles[i]);
            if (!c.empty() && _wcsicmp(c.c_str(), target.c_str()) == 0) { idx = (int)i; break; }
        }
        if (idx < 0) {   // 退而求其次：仅按最后一段文件名匹配
            for (size_t i = 0; i < m_book.chapterFiles.size(); ++i) {
                String c = fileNameOfPath(normalizeLinkPath(m_book.chapterFiles[i]));
                if (!c.empty() && _wcsicmp(c.c_str(), file.c_str()) == 0) { idx = (int)i; break; }
            }
        }
        if (idx < 0) { m_status.SetText(0, L"链接目标未找到"); return; }
        if (loadChapter(idx)) m_view.gotoParagraph(0);
    }

    LRESULT OnFileOpen(WORD, WORD, HWND, BOOL &) {
        CFileDialog dlg(TRUE, nullptr, nullptr, OFN_FILEMUSTEXIST | OFN_HIDEREADONLY,
            L"电子书 (*.epub;*.fb2;*.txt;*.html;*.htm;*.xhtml;*.rtf;*.tcr;*.pdb;*.prc;*.mobi)\0*.epub;*.fb2;*.txt;*.html;*.htm;*.xhtml;*.rtf;*.tcr;*.pdb;*.prc;*.mobi\0所有文件 (*.*)\0*.*\0\0", m_hWnd);
        if (dlg.DoModal() == IDOK) openBook(String(dlg.m_szFileName));
        return 0;
    }
    LRESULT OnFileClose(WORD, WORD, HWND, BOOL &) {
        m_book.clear();
        m_tocItems.clear(); m_tocLevelLast.clear(); m_lastSelectedChapter = -2;
        m_view.setBook(&m_book); m_toc.DeleteAllItems();
        SetWindowTextW(L"ReaderWTL"); m_status.SetText(0, L"就绪"); m_status.SetText(1, L"");
        return 0;
    }
    LRESULT OnFileExit(WORD, WORD, HWND, BOOL &) { PostMessageW(WM_CLOSE); return 0; }
    LRESULT OnToggleToc(WORD, WORD, HWND, BOOL &) {
        m_tocVisible = !m_tocVisible;
        m_toc.ShowWindow(m_tocVisible ? SW_SHOW : SW_HIDE);
        UIUpdateMenuBar(TRUE); UpdateLayout(); return 0;
    }
    LRESULT OnFullscreen(WORD, WORD, HWND, BOOL &) {
        m_fullscreen = !m_fullscreen;
        if (m_fullscreen) {
            ::GetWindowPlacement(m_hWnd, &m_savedWP);
            SetMenu(nullptr); ModifyStyle(WS_CAPTION | WS_THICKFRAME | WS_SYSMENU, 0, SWP_FRAMECHANGED);
            m_tocVisible = false; m_toc.ShowWindow(SW_HIDE); m_status.ShowWindow(SW_HIDE);
            ShowWindow(SW_MAXIMIZE);
        } else {
            ShowWindow(SW_RESTORE);
            ModifyStyle(0, WS_CAPTION | WS_THICKFRAME | WS_SYSMENU, SWP_FRAMECHANGED);
            SetMenuLoad(IDR_MENU);
            m_status.ShowWindow(SW_SHOW); m_tocVisible = true; m_toc.ShowWindow(SW_SHOW);
            ::SetWindowPlacement(m_hWnd, &m_savedWP);
        }
        UpdateLayout(); return 0;
    }
    LRESULT OnSettings(WORD, WORD, HWND, BOOL &) {
        SettingsDialog dlg;
        if (dlg.DoModal(m_hWnd) == IDOK) { Settings::instance().save(); m_view.relayout(); }
        return 0;
    }
    LRESULT OnNext(WORD, WORD, HWND, BOOL &) {
        // 翻到本章末尾后自动进入下一章；OnTimer 会把目录选中态同步到新章。
        if (m_view.pageDown()) switchChapter(1);
        return 0;
    }
    LRESULT OnPrev(WORD, WORD, HWND, BOOL &) {
        // 翻到本章开头且不在第一章时自动回到上一章。
        if (m_view.pageUp() && m_book.loadedChapter > 0) switchChapter(-1);
        return 0;
    }
    void switchChapter(int delta) {
        if (!m_format || m_book.chapterFiles.empty()) return;
        int c = m_book.loadedChapter + delta;
        if (c < 0 || c >= (int)m_book.chapterFiles.size()) return;
        loadChapter(c);
    }
    LRESULT OnNextChapter(WORD, WORD, HWND, BOOL &) { switchChapter(1); return 0; }
    LRESULT OnPrevChapter(WORD, WORD, HWND, BOOL &) { switchChapter(-1); return 0; }
    LRESULT OnAbout(WORD, WORD, HWND, BOOL &) {
        MessageBox(L"ReaderWTL 1.0\n纯 Win32 / WTL 离线阅读器\nEPUB 流式懒加载 · 单 EXE", L"关于", MB_ICONINFORMATION);
        return 0;
    }

    void restoreWindow() {
        Settings &s = Settings::instance();
        int x = s.getInt(L"Window/XPosition"), y = s.getInt(L"Window/YPosition");
        int w = s.getInt(L"Window/Width"), h = s.getInt(L"Window/Height");
        if (w > 200 && h > 200) ::MoveWindow(m_hWnd, x, y, w, h, TRUE);
    }
    void saveWindow() {
        if (IsIconic()) return;
        RECT rc; GetWindowRect(&rc);
        Settings &s = Settings::instance();
        s.setInt(L"Window/XPosition", rc.left); s.setInt(L"Window/YPosition", rc.top);
        s.setInt(L"Window/Width", rc.right - rc.left); s.setInt(L"Window/Height", rc.bottom - rc.top);
    }
    void SetMenuLoad(UINT id) { CMenu m; m.LoadMenuW(id); SetMenu(m.Detach()); }
};

} // namespace rd
