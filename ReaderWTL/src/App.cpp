// App.cpp - 程序入口：WTL 模块、消息循环、命令行打开文件
#include <atlbase.h>
#include <atlapp.h>
CAppModule _Module;

#include <atlwin.h>
#include "ui/MainFrame.h"
#include "core/Settings.h"
#include "core/Common.h"

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR lpCmdLine, int nCmdShow) {
    ::InitCommonControls();
    HRESULT hr = _Module.Init(nullptr, hInstance);
    if (FAILED(hr)) return 1;

    rd::Settings::instance().load();

    rd::MainFrame frame;
    frame.Create(nullptr);
    frame.ShowWindow(nCmdShow);
    frame.UpdateWindow();

    if (lpCmdLine && *lpCmdLine) {
        rd::String arg = lpCmdLine;
        if (!arg.empty() && arg[0] == L'"') {
            size_t e = arg.find(L'"', 1);
            if (e != rd::String::npos) arg = arg.substr(1, e - 1);
        }
        if (rd::FileExists(arg)) frame.openBook(arg);
    }

    CMessageLoop theLoop;
    _Module.AddMessageLoop(&theLoop);
    int ret = theLoop.Run();
    _Module.RemoveMessageLoop();

    rd::Settings::instance().save();
    _Module.Term();
    return ret;
}
