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

    // --load "ProfileName" or --load ProfileName
    auto loadPos = cmdLine.find(L"--load ");
    if (loadPos != std::wstring::npos) {
        loadProfile = cmdLine.substr(loadPos + 7);
        if (!loadProfile.empty() && loadProfile.front() == L'"') {
            loadProfile.erase(0, 1);
            auto end = loadProfile.find(L'"');
            if (end != std::wstring::npos) loadProfile.erase(end);
        } else {
            // Unquoted: stop at next space
            auto spaceEnd = loadProfile.find(L' ');
            if (spaceEnd != std::wstring::npos) loadProfile.erase(spaceEnd);
        }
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
            // URL-decode percent-encoded characters (e.g., %20 -> space)
            std::wstring decoded;
            decoded.reserve(loadProfile.size());
            for (size_t i = 0; i < loadProfile.size(); ++i) {
                if (loadProfile[i] == L'%' && i + 2 < loadProfile.size()) {
                    wchar_t hi = loadProfile[i + 1];
                    wchar_t lo = loadProfile[i + 2];
                    auto hexVal = [](wchar_t c) -> int {
                        if (c >= L'0' && c <= L'9') return c - L'0';
                        if (c >= L'A' && c <= L'F') return 10 + c - L'A';
                        if (c >= L'a' && c <= L'f') return 10 + c - L'a';
                        return -1;
                    };
                    int h = hexVal(hi), l = hexVal(lo);
                    if (h >= 0 && l >= 0) {
                        decoded += static_cast<wchar_t>(h * 16 + l);
                        i += 2;
                        continue;
                    }
                }
                decoded += loadProfile[i];
            }
            loadProfile = std::move(decoded);
        }
    }

    int result = App::Instance().Run(hInstance, nCmdShow, loadProfile);

    Log::Shutdown();
    CoUninitialize();
    return result;
}
