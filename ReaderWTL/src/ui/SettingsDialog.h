// SettingsDialog.h - 设置对话框：原生 Tab + 控件，映射勘察出的本地设置项
#pragma once
#include <atlbase.h>
#include <atlapp.h>
#include <atlwin.h>
#include <atlctrls.h>
#include "../res/resource.h"
#include "../core/Settings.h"

namespace rd {

class SettingsDialog : public CDialogImpl<SettingsDialog> {
public:
    enum { IDD = IDD_SETTINGS };

    BEGIN_MSG_MAP(SettingsDialog)
        MESSAGE_HANDLER(WM_INITDIALOG, OnInitDialog)
        COMMAND_ID_HANDLER(IDOK, OnOK)
        COMMAND_ID_HANDLER(IDCANCEL, OnCancel)
        NOTIFY_HANDLER(IDC_TAB_SETTINGS, TCN_SELCHANGE, OnTabChange)
    END_MSG_MAP()

    LRESULT OnInitDialog(UINT, WPARAM, LPARAM, BOOL &) {
        CenterWindow(GetParent());
        m_tab = GetDlgItem(IDC_TAB_SETTINGS);
        TCITEMW ti = {}; ti.mask = TCIF_TEXT;
        ti.pszText = (LPWSTR)L"字体与排版"; m_tab.InsertItem(0, &ti);
        ti.pszText = (LPWSTR)L"页边距"; m_tab.InsertItem(1, &ti);
        ti.pszText = (LPWSTR)L"行为"; m_tab.InsertItem(2, &ti);
        m_tab.SetCurSel(0);

        Settings &s = Settings::instance();
        fillFontCombo(s.getString(L"Style/fontFamily"));
        fillSizeCombo(s.getInt(L"Style/fontSize"));

        SetDlgItemTextW(IDC_EDIT_LH, std::to_wstring((int)(s.getDouble(L"Style/lineSpacing") * 100)).c_str());
        SetDlgItemInt(IDC_EDIT_LM, s.getInt(L"Options/LeftMargin"), FALSE);
        SetDlgItemInt(IDC_EDIT_RM, s.getInt(L"Options/RightMargin"), FALSE);
        SetDlgItemInt(IDC_EDIT_TM, s.getInt(L"Options/TopMargin"), FALSE);
        SetDlgItemInt(IDC_EDIT_BM, s.getInt(L"Options/BottomMargin"), FALSE);
        CheckDlgButton(IDC_CHK_AUTOHYPH, s.getBool(L"Style/autoHyphenation") ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(IDC_CHK_TIME, s.getBool(L"Indicator/Time") ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(IDC_CHK_POSITION, s.getBool(L"Indicator/PositionText") ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(IDC_CHK_SCANSUBDIRS, s.getBool(L"Options/ScanSubdirs") ? BST_CHECKED : BST_UNCHECKED);
        SetDlgItemTextW(IDC_EDIT_BOOKPATH, s.getString(L"Options/BookPath").c_str());

        showPage(0); // 初始化后只显示第 0 页（标签也随页隐藏）
        return TRUE;
    }

    LRESULT OnTabChange(int, NMHDR *, BOOL &) { showPage(m_tab.GetCurSel()); return 0; }

    void showPage(int idx) {
        if (idx < 0 || idx > 2) return;
        // 静态标签（LTEXT）现在都有独立 ID，必须和控件成对显示/隐藏，否则三页文字会叠加
        static const int groups[3][10] = {
            { IDC_LBL_FONTFAMILY, IDC_EDIT_FONTFAMILY, IDC_LBL_FONTSIZE, IDC_EDIT_FONTSIZE,
              IDC_LBL_LINESPACING, IDC_EDIT_LH, IDC_CHK_AUTOHYPH, 0, 0, 0 },
            { IDC_LBL_LEFTMARGIN, IDC_EDIT_LM, IDC_LBL_RIGHTMARGIN, IDC_EDIT_RM,
              IDC_LBL_TOPMARGIN, IDC_EDIT_TM, IDC_LBL_BOTTOMMARGIN, IDC_EDIT_BM, 0, 0 },
            { IDC_CHK_TIME, IDC_CHK_POSITION, IDC_CHK_SCANSUBDIRS, IDC_LBL_BOOKPATH,
              IDC_EDIT_BOOKPATH, IDC_BTN_BROWSE, 0, 0, 0, 0 }
        };
        for (int g = 0; g < 3; ++g)
            for (int i = 0; i < 10; ++i) {
                if (!groups[g][i]) continue;
                GetDlgItem(groups[g][i]).ShowWindow(g == idx ? SW_SHOW : SW_HIDE);
            }
    }

    LRESULT OnOK(WORD, WORD, HWND, BOOL &) {
        Settings &s = Settings::instance();
        wchar_t buf[512] = {};

        CComboBox cbFont(GetDlgItem(IDC_EDIT_FONTFAMILY));
        int sel = cbFont.GetCurSel();
        if (sel != CB_ERR) {
            cbFont.GetLBText(sel, buf);
            s.setString(L"Style/fontFamily", buf);
        }
        CComboBox cbSize(GetDlgItem(IDC_EDIT_FONTSIZE));
        sel = cbSize.GetCurSel();
        if (sel != CB_ERR) {
            cbSize.GetLBText(sel, buf);
            int fs = _wtoi(buf);
            if (fs > 0) s.setInt(L"Style/fontSize", fs);
        }

        GetDlgItemTextW(IDC_EDIT_LH, buf, 512); s.setDouble(L"Style/lineSpacing", _wtof(buf) / 100.0);
        s.setInt(L"Style/lineSpacingPercent", _wtof(buf));
        s.setInt(L"Options/LeftMargin",   GetDlgItemInt(IDC_EDIT_LM, nullptr, FALSE));
        s.setInt(L"Options/RightMargin",  GetDlgItemInt(IDC_EDIT_RM, nullptr, FALSE));
        s.setInt(L"Options/TopMargin",    GetDlgItemInt(IDC_EDIT_TM, nullptr, FALSE));
        s.setInt(L"Options/BottomMargin", GetDlgItemInt(IDC_EDIT_BM, nullptr, FALSE));
        s.setBool(L"Style/autoHyphenation", IsDlgButtonChecked(IDC_CHK_AUTOHYPH) == BST_CHECKED);
        s.setBool(L"Indicator/Time", IsDlgButtonChecked(IDC_CHK_TIME) == BST_CHECKED);
        s.setBool(L"Indicator/PositionText", IsDlgButtonChecked(IDC_CHK_POSITION) == BST_CHECKED);
        s.setBool(L"Options/ScanSubdirs", IsDlgButtonChecked(IDC_CHK_SCANSUBDIRS) == BST_CHECKED);
        GetDlgItemTextW(IDC_EDIT_BOOKPATH, buf, 512); s.setString(L"Options/BookPath", buf);
        EndDialog(IDOK); return 0;
    }
    LRESULT OnCancel(WORD, WORD, HWND, BOOL &) { EndDialog(IDCANCEL); return 0; }

private:
    // EnumFontFamiliesEx 回调：只收 TrueType 字体，跳过竖排(@)字体，按名字去重
    static int CALLBACK enumFontProc(const LOGFONTW *lf, const TEXTMETRICW *, DWORD fontType, LPARAM lp) {
        if (!(fontType & TRUETYPE_FONTTYPE)) return TRUE;
        if (!lf || lf->lfFaceName[0] == L'@') return TRUE;
        CComboBox *combo = reinterpret_cast<CComboBox *>(lp);
        if (combo->FindStringExact(-1, lf->lfFaceName) == CB_ERR)
            combo->AddString(lf->lfFaceName);
        return TRUE;
    }

    void fillFontCombo(const String &current) {
        CComboBox combo(GetDlgItem(IDC_EDIT_FONTFAMILY));
        LOGFONTW lf = {};
        lf.lfCharSet = DEFAULT_CHARSET;
        lf.lfPitchAndFamily = 0;
        HDC hdc = ::GetDC(m_hWnd);
        if (hdc) {
            ::EnumFontFamiliesExW(hdc, &lf, &SettingsDialog::enumFontProc,
                                  reinterpret_cast<LPARAM>(&combo), 0);
            ::ReleaseDC(m_hWnd, hdc);
        }
        String fam(current);
        if (fam.empty()) fam = L"Segoe UI";
        int sel = combo.FindStringExact(-1, fam.c_str());
        if (sel == CB_ERR) sel = combo.AddString(fam.c_str());
        combo.SetCurSel(sel);
    }

    void fillSizeCombo(int current) {
        CComboBox combo(GetDlgItem(IDC_EDIT_FONTSIZE));
        static const int sizes[] = { 12, 14, 16, 18, 20, 22, 24, 26, 28, 32, 36, 48 };
        int best = 0, bestDiff = 0x7fffffff;
        for (int n : sizes) {
            int idx = combo.AddString(std::to_wstring(n).c_str());
            int diff = n >= current ? n - current : current - n;
            if (idx != CB_ERR && diff < bestDiff) { bestDiff = diff; best = idx; }
        }
        combo.SetCurSel(best);
    }

    CTabCtrl m_tab;
};

} // namespace rd
