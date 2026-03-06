#include "spos/App.h"
#include "spos/Log.h"

#include <Windows.h>
#include <commctrl.h>
#include <objbase.h>
#include <string>

#pragma comment(lib, "comctl32.lib")
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, LPWSTR lpCmdLine, int nCmdShow) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_LISTVIEW_CLASSES | ICC_BAR_CLASSES };
    InitCommonControlsEx(&icc);

    Log::Init();

    // Parse command line
    std::wstring cmdLine = lpCmdLine ? lpCmdLine : L"";
    std::wstring loadProfile;

    // --load "ProfileName"
    auto loadPos = cmdLine.find(L"--load ");
    if (loadPos != std::wstring::npos) {
        loadProfile = cmdLine.substr(loadPos + 7);
        if (!loadProfile.empty() && loadProfile.front() == L'"') {
            loadProfile.erase(0, 1);
            auto end = loadProfile.find(L'"');
            if (end != std::wstring::npos) loadProfile.erase(end);
        }
        // Trim trailing whitespace
        while (!loadProfile.empty() && loadProfile.back() == L' ')
            loadProfile.pop_back();
    }

    // --uri "spos://load/ProfileName"
    auto uriPos = cmdLine.find(L"--uri ");
    if (uriPos != std::wstring::npos) {
        std::wstring uri = cmdLine.substr(uriPos + 6);
        if (!uri.empty() && uri.front() == L'"') {
            uri.erase(0, 1);
            auto end = uri.find(L'"');
            if (end != std::wstring::npos) uri.erase(end);
        }
        std::wstring prefix = L"spos://load/";
        if (uri.find(prefix) == 0) {
            loadProfile = uri.substr(prefix.size());
        }
    }

    int result = App::Instance().Run(hInstance, nCmdShow, loadProfile);

    Log::Shutdown();
    CoUninitialize();
    return result;
}
