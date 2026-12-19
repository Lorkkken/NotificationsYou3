#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <shobjidl.h>
#include <shellapi.h>
#include <commctrl.h>
#include <cwchar>
#include <string>
#include <vector>

static const wchar_t* kAppName        = L"NotificationsYou3";
static const wchar_t* kAppVersion     = L"1.2.1";
static const wchar_t* kAppAuthor      = L"Lorkken";
static const wchar_t* kExeFileName    = L"NotificationsYou3.exe";
static const wchar_t* kUninstFileName = L"Uninstall.exe";
static const wchar_t* kRunRegKey      = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const wchar_t* kRunValueName   = L"NotificationsYou3";
static const wchar_t* kOwnRegKey      = L"Software\\NotificationsYou3";
static const wchar_t* kUninstallKey   = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\NotificationsYou3";
static const wchar_t* kWinNotifKey    = L"Software\\Microsoft\\Windows\\CurrentVersion\\Notifications\\Settings";

enum ControlId : int {
    IDC_EDIT_DIR     = 201,
    IDC_BTN_BROWSE   = 202,
    IDC_CHK_AUTO     = 203,
    IDC_CHK_HIDE_WIN = 204,
    IDC_CHK_SHORTCUT = 205,
    IDC_CHK_LAUNCH   = 206,
    IDC_BTN_INSTALL  = 207,
    IDC_BTN_CANCEL   = 208,
    IDC_LBL_STATUS   = 209,
};

struct InstallerState {
    HWND hwnd = nullptr;
    HWND editDir = nullptr;
    HWND chkAuto = nullptr;
    HWND chkHideWin = nullptr;
    HWND chkShortcut = nullptr;
    HWND chkLaunch = nullptr;
    HWND btnInstall = nullptr;
    HWND lblStatus = nullptr;
    HFONT fontTitle = nullptr;
    HFONT fontSub = nullptr;
    HFONT fontUi = nullptr;
    HBRUSH bgBrush = nullptr;
};

static std::wstring GetEnvVar(const wchar_t* name) {
    wchar_t buf[MAX_PATH * 2]{};
    DWORD n = GetEnvironmentVariableW(name, buf, _countof(buf));
    return (n > 0 && n < _countof(buf)) ? std::wstring(buf) : L"";
}

static bool CreateDirRecursive(const std::wstring& path) {
    if (path.empty()) return false;
    std::wstring cur;
    for (size_t i = 0; i < path.size(); ++i) {
        cur.push_back(path[i]);
        if (path[i] == L'\\' || path[i] == L'/' || i + 1 == path.size()) {
            if (cur.size() > 3) CreateDirectoryW(cur.c_str(), nullptr);
        }
    }
    DWORD attr = GetFileAttributesW(path.c_str());
    return (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY));
}

static void StopRunningInstance() {
    HWND mgr = FindWindowW(L"NotificationsYou3ManagerClass", nullptr);
    if (mgr) {
        PostMessageW(mgr, WM_CLOSE, 0, 0);
        for (int i = 0; i < 20; ++i) {
            Sleep(100);
            if (!FindWindowW(L"NotificationsYou3ManagerClass", nullptr)) break;
        }
    }
}

static void ApplyHideWindowsBanners(bool hide) {
    HKEY ownKey = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kOwnRegKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &ownKey, nullptr) == ERROR_SUCCESS) {
        DWORD v = hide ? 1 : 0;
        RegSetValueExW(ownKey, L"HideStockBanners", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&v), sizeof(v));
        RegCloseKey(ownKey);
    }

    HKEY root = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kWinNotifKey, 0, KEY_READ, &root) == ERROR_SUCCESS) {
        wchar_t subName[512]{};
        DWORD idx = 0;
        while (true) {
            DWORD len = _countof(subName);
            if (RegEnumKeyExW(root, idx++, subName, &len, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
            std::wstring full = std::wstring(kWinNotifKey) + L"\\" + subName;
            HKEY sub = nullptr;
            if (hide) {
                if (RegOpenKeyExW(HKEY_CURRENT_USER, full.c_str(), 0, KEY_SET_VALUE, &sub) == ERROR_SUCCESS) {
                    DWORD zero = 0;
                    RegSetValueExW(sub, L"ShowBanner", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&zero), sizeof(zero));
                    RegCloseKey(sub);
                }
            } else {
                if (RegOpenKeyExW(HKEY_CURRENT_USER, full.c_str(), 0, KEY_SET_VALUE, &sub) == ERROR_SUCCESS) {
                    RegDeleteValueW(sub, L"ShowBanner");
                    RegCloseKey(sub);
                }
            }
        }
        RegCloseKey(root);
    }

    if (hide) {
        const wchar_t* commonIds[] = {
            L"com.squirrel.Discord.Discord",
            L"Telegram.TelegramDesktop",
            L"org.telegram.desktop",
            L"Mozilla.Firefox",
            L"308046B0AF4A39CB",
            L"Chrome",
            L"MSEdge",
            L"SpotifyAB.SpotifyMusic_zpdnekdrzrea0!Spotify"
        };
        for (const wchar_t* id : commonIds) {
            std::wstring full = std::wstring(kWinNotifKey) + L"\\" + id;
            HKEY sub = nullptr;
            if (RegCreateKeyExW(HKEY_CURRENT_USER, full.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &sub, nullptr) == ERROR_SUCCESS) {
                DWORD zero = 0;
                RegSetValueExW(sub, L"ShowBanner", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&zero), sizeof(zero));
                RegCloseKey(sub);
            }
        }
    }
}

static bool WriteEmbeddedPayload(HINSTANCE hInst, const std::wstring& dstPath) {
    HRSRC res = FindResourceW(hInst, MAKEINTRESOURCEW(101), RT_RCDATA);
    if (res) {
        HGLOBAL hMem = LoadResource(hInst, res);
        DWORD sz = SizeofResource(hInst, res);
        const void* ptr = LockResource(hMem);
        if (ptr && sz > 0) {
            HANDLE hFile = CreateFileW(dstPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (hFile != INVALID_HANDLE_VALUE) {
                DWORD written = 0;
                BOOL ok = WriteFile(hFile, ptr, sz, &written, nullptr);
                CloseHandle(hFile);
                if (ok && written == sz) return true;
            }
        }
    }

    wchar_t selfPath[MAX_PATH]{};
    GetModuleFileNameW(nullptr, selfPath, MAX_PATH);
    std::wstring s(selfPath);
    size_t pos = s.find_last_of(L"\\/");
    std::wstring nearExe = (pos != std::wstring::npos ? s.substr(0, pos + 1) : L"") + kExeFileName;
    if (GetFileAttributesW(nearExe.c_str()) != INVALID_FILE_ATTRIBUTES) {
        return CopyFileW(nearExe.c_str(), dstPath.c_str(), FALSE) != FALSE;
    }
    return false;
}

static bool CreateShortcut(const std::wstring& lnkPath, const std::wstring& targetExe, const std::wstring& workDir) {
    IShellLinkW* psl = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&psl))) || !psl) return false;
    psl->SetPath(targetExe.c_str());
    psl->SetWorkingDirectory(workDir.c_str());
    psl->SetDescription(L"NotificationsYou3 by Lorkken");

    IPersistFile* ppf = nullptr;
    bool ok = false;
    if (SUCCEEDED(psl->QueryInterface(IID_PPV_ARGS(&ppf))) && ppf) {
        ok = SUCCEEDED(ppf->Save(lnkPath.c_str(), TRUE));
        ppf->Release();
    }
    psl->Release();
    return ok;
}

static std::wstring GetStartMenuShortcutPath() {
    std::wstring appData = GetEnvVar(L"APPDATA");
    if (appData.empty()) return L"";
    return appData + L"\\Microsoft\\Windows\\Start Menu\\Programs\\NotificationsYou3.lnk";
}

static void SetRegString(HKEY root, const wchar_t* subKey, const wchar_t* name, const std::wstring& val) {
    HKEY hk = nullptr;
    if (RegCreateKeyExW(root, subKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &hk, nullptr) == ERROR_SUCCESS) {
        RegSetValueExW(hk, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(val.c_str()), static_cast<DWORD>((val.size() + 1) * sizeof(wchar_t)));
        RegCloseKey(hk);
    }
}

static std::wstring BrowseFolderDialog(HWND owner, const std::wstring& current) {
    std::wstring chosen;
    IFileOpenDialog* pfd = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&pfd))) && pfd) {
        DWORD opts = 0;
        pfd->GetOptions(&opts);
        pfd->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
        pfd->SetTitle(L"\x0412\x044B\x0431\x0435\x0440\x0438\x0442\x0435 \x043F\x0430\x043F\x043A\x0443 \x0443\x0441\x0442\x0430\x043D\x043E\x0432\x043A\x0438");

        if (!current.empty()) {
            IShellItem* initFolder = nullptr;
            if (SUCCEEDED(SHCreateItemFromParsingName(current.c_str(), nullptr, IID_PPV_ARGS(&initFolder))) && initFolder) {
                pfd->SetFolder(initFolder);
                initFolder->Release();
            }
        }
        if (SUCCEEDED(pfd->Show(owner))) {
            IShellItem* psi = nullptr;
            if (SUCCEEDED(pfd->GetResult(&psi)) && psi) {
                PWSTR psz = nullptr;
                if (SUCCEEDED(psi->GetDisplayName(SIGDN_FILESYSPATH, &psz)) && psz) {
                    chosen = psz;
                    CoTaskMemFree(psz);
                }
                psi->Release();
            }
        }
        pfd->Release();
    }
    return chosen;
}

static void RunUninstall() {
    if (MessageBoxW(
        nullptr,
        L"\x0423\x0434\x0430\x043B\x0438\x0442\x044C NotificationsYou3 \x0438 \x0432\x043E\x0441\x0441\x0442\x0430\x043D\x043E\x0432\x0438\x0442\x044C \x0441\x0442\x0430\x043D\x0434\x0430\x0440\x0442\x043D\x044B\x0435 \x0431\x0430\x043D\x043D\x0435\x0440\x044B Windows?",
        kAppName,
        MB_YESNO | MB_ICONQUESTION
    ) != IDYES) {
        return;
    }

    StopRunningInstance();
    ApplyHideWindowsBanners(false);

    HKEY runKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunRegKey, 0, KEY_SET_VALUE, &runKey) == ERROR_SUCCESS) {
        RegDeleteValueW(runKey, kRunValueName);
        RegCloseKey(runKey);
    }

    RegDeleteTreeW(HKEY_CURRENT_USER, kOwnRegKey);
    RegDeleteTreeW(HKEY_CURRENT_USER, kUninstallKey);

    std::wstring lnk = GetStartMenuShortcutPath();
    if (!lnk.empty()) DeleteFileW(lnk.c_str());

    wchar_t selfPath[MAX_PATH]{};
    GetModuleFileNameW(nullptr, selfPath, MAX_PATH);
    std::wstring self(selfPath);
    size_t slash = self.find_last_of(L"\\/");
    std::wstring dir = (slash != std::wstring::npos) ? self.substr(0, slash) : L"";
    if (!dir.empty()) {
        std::wstring mainExe = dir + L"\\" + kExeFileName;
        DeleteFileW(mainExe.c_str());

        std::wstring cmd = L"/c ping 127.0.0.1 -n 2 > nul & rmdir /s /q \"" + dir + L"\"";
        ShellExecuteW(nullptr, L"open", L"cmd.exe", cmd.c_str(), nullptr, SW_HIDE);
    }

    MessageBoxW(nullptr, L"\x041F\x0440\x043E\x0433\x0440\x0430\x043C\x043C\x0430 \x0443\x0441\x043F\x0435\x0448\x043D\x043E \x0443\x0434\x0430\x043B\x0435\x043D\x0430.", kAppName, MB_OK | MB_ICONINFORMATION);
}

static void PerformInstall(InstallerState* st) {
    wchar_t dirBuf[MAX_PATH * 2]{};
    GetWindowTextW(st->editDir, dirBuf, _countof(dirBuf));
    std::wstring installDir = dirBuf;
    while (!installDir.empty() && (installDir.back() == L'\\' || installDir.back() == L'/')) {
        installDir.pop_back();
    }
    if (installDir.empty()) {
        MessageBoxW(st->hwnd, L"\x0423\x043A\x0430\x0436\x0438\x0442\x0435 \x043F\x0430\x043F\x043A\x0443 \x0443\x0441\x0442\x0430\x043D\x043E\x0432\x043A\x0438.", kAppName, MB_OK | MB_ICONWARNING);
        return;
    }

    SetWindowTextW(st->lblStatus, L"\x041E\x0441\x0442\x0430\x043D\x043E\x0432\x043A\x0430 \x0440\x0430\x0431\x043E\x0442\x0430\x044E\x0449\x0435\x0439 \x043A\x043E\x043F\x0438\x0438...");
    StopRunningInstance();

    if (!CreateDirRecursive(installDir)) {
        MessageBoxW(st->hwnd, L"\x041D\x0435 \x0443\x0434\x0430\x043B\x043E\x0441\x044C \x0441\x043E\x0437\x0434\x0430\x0442\x044C \x043F\x0430\x043F\x043A\x0443 \x0443\x0441\x0442\x0430\x043D\x043E\x0432\x043A\x0438. \x041F\x0440\x043E\x0432\x0435\x0440\x044C\x0442\x0435 \x043F\x0440\x0430\x0432\x0430 \x0434\x043E\x0441\x0442\x0443\x043F\x0430.", kAppName, MB_OK | MB_ICONERROR);
        return;
    }

    SetWindowTextW(st->lblStatus, L"\x041A\x043E\x043F\x0438\x0440\x043E\x0432\x0430\x043D\x0438\x0435 \x0444\x0430\x0439\x043B\x043E\x0432...");
    std::wstring targetExe = installDir + L"\\" + kExeFileName;
    if (!WriteEmbeddedPayload(GetModuleHandleW(nullptr), targetExe)) {
        MessageBoxW(st->hwnd, L"\x041D\x0435 \x0443\x0434\x0430\x043B\x043E\x0441\x044C \x0437\x0430\x043F\x0438\x0441\x0430\x0442\x044C NotificationsYou3.exe!", kAppName, MB_OK | MB_ICONERROR);
        return;
    }

    wchar_t selfPath[MAX_PATH]{};
    GetModuleFileNameW(nullptr, selfPath, MAX_PATH);
    std::wstring uninstExe = installDir + L"\\" + kUninstFileName;
    CopyFileW(selfPath, uninstExe.c_str(), FALSE);

    bool doAuto = (SendMessageW(st->chkAuto, BM_GETCHECK, 0, 0) == BST_CHECKED);
    if (doAuto) {
        SetRegString(HKEY_CURRENT_USER, kRunRegKey, kRunValueName, L"\"" + targetExe + L"\"");
    } else {
        HKEY rk = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunRegKey, 0, KEY_SET_VALUE, &rk) == ERROR_SUCCESS) {
            RegDeleteValueW(rk, kRunValueName);
            RegCloseKey(rk);
        }
    }

    bool doHide = (SendMessageW(st->chkHideWin, BM_GETCHECK, 0, 0) == BST_CHECKED);
    SetWindowTextW(st->lblStatus, L"\x041D\x0430\x0441\x0442\x0440\x043E\x0439\x043A\x0430 \x0443\x0432\x0435\x0434\x043E\x043C\x043B\x0435\x043D\x0438\x0439 Windows...");
    ApplyHideWindowsBanners(doHide);

    if (SendMessageW(st->chkShortcut, BM_GETCHECK, 0, 0) == BST_CHECKED) {
        std::wstring lnk = GetStartMenuShortcutPath();
        if (!lnk.empty()) CreateShortcut(lnk, targetExe, installDir);
    }

    SetRegString(HKEY_CURRENT_USER, kOwnRegKey, L"InstallDir", installDir);
    SetRegString(HKEY_CURRENT_USER, kUninstallKey, L"DisplayName", kAppName);
    SetRegString(HKEY_CURRENT_USER, kUninstallKey, L"DisplayIcon", targetExe);
    SetRegString(HKEY_CURRENT_USER, kUninstallKey, L"InstallLocation", installDir);
    SetRegString(HKEY_CURRENT_USER, kUninstallKey, L"UninstallString", L"\"" + uninstExe + L"\" --uninstall");
    SetRegString(HKEY_CURRENT_USER, kUninstallKey, L"DisplayVersion", kAppVersion);
    SetRegString(HKEY_CURRENT_USER, kUninstallKey, L"Publisher", kAppAuthor);

    if (SendMessageW(st->chkLaunch, BM_GETCHECK, 0, 0) == BST_CHECKED) {
        ShellExecuteW(nullptr, L"open", targetExe.c_str(), nullptr, installDir.c_str(), SW_SHOWNORMAL);
    }

    SetWindowTextW(st->lblStatus, L"\x0423\x0441\x0442\x0430\x043D\x043E\x0432\x043A\x0430 \x0437\x0430\x0432\x0435\x0440\x0448\x0435\x043D\x0430!");
    MessageBoxW(st->hwnd, L"\x0423\x0441\x0442\x0430\x043D\x043E\x0432\x043A\x0430 \x0443\x0441\x043F\x0435\x0448\x043D\x043E \x0437\x0430\x0432\x0435\x0440\x0448\x0435\x043D\x0430!", kAppName, MB_OK | MB_ICONINFORMATION);
    PostQuitMessage(0);
}

static LRESULT CALLBACK InstallerWndProc(HWND h, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* st = reinterpret_cast<InstallerState*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        st = reinterpret_cast<InstallerState*>(cs->lpCreateParams);
        st->hwnd = h;
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
        return TRUE;
    }
    if (!st) return DefWindowProcW(h, msg, wParam, lParam);

    switch (msg) {
    case WM_CREATE: {
        st->bgBrush = CreateSolidBrush(RGB(245, 247, 252));
        st->fontTitle = CreateFontW(22, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        st->fontSub   = CreateFontW(15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        st->fontUi    = CreateFontW(16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");

        std::wstring defDir = GetEnvVar(L"LOCALAPPDATA") + L"\\NotificationsYou3";

        HWND lblDir = CreateWindowExW(0, L"STATIC", L"\x041F\x0430\x043F\x043A\x0430 \x0443\x0441\x0442\x0430\x043D\x043E\x0432\x043A\x0438:", WS_CHILD | WS_VISIBLE, 24, 96, 300, 20, h, nullptr, nullptr, nullptr);
        st->editDir = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", defDir.c_str(), WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 24, 120, 356, 28, h, reinterpret_cast<HMENU>(IDC_EDIT_DIR), nullptr, nullptr);
        HWND btnBrowse = CreateWindowExW(0, L"BUTTON", L"\x041E\x0431\x0437\x043E\x0440...", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 388, 120, 96, 28, h, reinterpret_cast<HMENU>(IDC_BTN_BROWSE), nullptr, nullptr);

        st->chkAuto     = CreateWindowExW(0, L"BUTTON", L"\x0417\x0430\x043F\x0443\x0441\x043A\x0430\x0442\x044C \x043F\x0440\x0438 \x0432\x043A\x043B\x044E\x0447\x0435\x043D\x0438\x0438 Windows", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 24, 168, 450, 24, h, reinterpret_cast<HMENU>(IDC_CHK_AUTO), nullptr, nullptr);
        st->chkHideWin  = CreateWindowExW(0, L"BUTTON", L"\x0421\x043A\x0440\x044B\x0442\x044C \x0441\x0442\x0430\x043D\x0434\x0430\x0440\x0442\x043D\x044B\x0435 \x0443\x0432\x0435\x0434\x043E\x043C\x043B\x0435\x043D\x0438\x044F Windows (\x0431\x0430\x043D\x043D\x0435\x0440\x044B)", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 24, 198, 460, 24, h, reinterpret_cast<HMENU>(IDC_CHK_HIDE_WIN), nullptr, nullptr);
        st->chkShortcut = CreateWindowExW(0, L"BUTTON", L"\x0421\x043E\x0437\x0434\x0430\x0442\x044C \x044F\x0440\x043B\x044B\x043A \x0432 \x043C\x0435\x043D\x044E \x00AB\x041F\x0443\x0441\x043A\x00BB", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 24, 228, 450, 24, h, reinterpret_cast<HMENU>(IDC_CHK_SHORTCUT), nullptr, nullptr);
        st->chkLaunch   = CreateWindowExW(0, L"BUTTON", L"\x0417\x0430\x043F\x0443\x0441\x0442\x0438\x0442\x044C \x0441\x0440\x0430\x0437\x0443 \x043F\x043E\x0441\x043B\x0435 \x0443\x0441\x0442\x0430\x043D\x043E\x0432\x043A\x0438", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 24, 258, 450, 24, h, reinterpret_cast<HMENU>(IDC_CHK_LAUNCH), nullptr, nullptr);

        st->lblStatus  = CreateWindowExW(0, L"STATIC", L"\x0413\x043E\x0442\x043E\x0432\x043E \x043A \x0443\x0441\x0442\x0430\x043D\x043E\x0432\x043A\x0435.", WS_CHILD | WS_VISIBLE, 24, 304, 250, 22, h, reinterpret_cast<HMENU>(IDC_LBL_STATUS), nullptr, nullptr);
        st->btnInstall = CreateWindowExW(0, L"BUTTON", L"\x0423\x0441\x0442\x0430\x043D\x043E\x0432\x0438\x0442\x044C", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 266, 336, 112, 34, h, reinterpret_cast<HMENU>(IDC_BTN_INSTALL), nullptr, nullptr);
        HWND btnCancel = CreateWindowExW(0, L"BUTTON", L"\x041E\x0442\x043C\x0435\x043D\x0430", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 386, 336, 98, 34, h, reinterpret_cast<HMENU>(IDC_BTN_CANCEL), nullptr, nullptr);

        for (HWND ctrl : { lblDir, st->editDir, btnBrowse, st->chkAuto, st->chkHideWin, st->chkShortcut, st->chkLaunch, st->lblStatus, st->btnInstall, btnCancel }) {
            SendMessageW(ctrl, WM_SETFONT, reinterpret_cast<WPARAM>(st->fontUi), TRUE);
        }
        SendMessageW(st->chkAuto, BM_SETCHECK, BST_CHECKED, 0);
        SendMessageW(st->chkHideWin, BM_SETCHECK, BST_CHECKED, 0);
        SendMessageW(st->chkShortcut, BM_SETCHECK, BST_CHECKED, 0);
        SendMessageW(st->chkLaunch, BM_SETCHECK, BST_CHECKED, 0);
        return 0;
    }

    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(h, &ps);
        RECT rc{};
        GetClientRect(h, &rc);

        RECT hdr{ 0, 0, rc.right, 78 };
        HBRUSH hdrBrush = CreateSolidBrush(RGB(22, 28, 45));
        FillRect(hdc, &hdr, hdrBrush);
        DeleteObject(hdrBrush);

        RECT accentLine{ 0, 76, rc.right, 78 };
        HBRUSH accBrush = CreateSolidBrush(RGB(56, 189, 248));
        FillRect(hdc, &accentLine, accBrush);
        DeleteObject(accBrush);

        SetBkMode(hdc, TRANSPARENT);
        SelectObject(hdc, st->fontTitle);
        SetTextColor(hdc, RGB(248, 250, 255));
        const wchar_t* hdrTitle = L"NotificationsYou3";
        TextOutW(hdc, 24, 16, hdrTitle, static_cast<int>(wcslen(hdrTitle)));

        SelectObject(hdc, st->fontSub);
        SetTextColor(hdc, RGB(148, 180, 230));
        const wchar_t* hdrSub = L"\x0412\x0435\x0440\x0441\x0438\x044F 1.2.1 \x2022 \x0410\x0432\x0442\x043E\x0440: Lorkken";
        TextOutW(hdc, 24, 46, hdrSub, static_cast<int>(wcslen(hdrSub)));

        EndPaint(h, &ps);
        return 0;
    }

    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN: {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(30, 35, 48));
        return reinterpret_cast<LRESULT>(st->bgBrush);
    }

    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case IDC_BTN_BROWSE: {
            wchar_t cur[MAX_PATH * 2]{};
            GetWindowTextW(st->editDir, cur, _countof(cur));
            std::wstring picked = BrowseFolderDialog(h, cur);
            if (!picked.empty()) {
                if (picked.find(L"NotificationsYou3") == std::wstring::npos) {
                    if (picked.back() != L'\\') picked.push_back(L'\\');
                    picked += L"NotificationsYou3";
                }
                SetWindowTextW(st->editDir, picked.c_str());
            }
            return 0;
        }
        case IDC_BTN_INSTALL:
            EnableWindow(st->btnInstall, FALSE);
            PerformInstall(st);
            EnableWindow(st->btnInstall, TRUE);
            return 0;

        case IDC_BTN_CANCEL:
            PostQuitMessage(0);
            return 0;
        }
        return 0;

    case WM_DESTROY:
        if (st->fontTitle) DeleteObject(st->fontTitle);
        if (st->fontSub) DeleteObject(st->fontSub);
        if (st->fontUi) DeleteObject(st->fontUi);
        if (st->bgBrush) DeleteObject(st->bgBrush);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    InitCommonControls();

    if (wcsstr(GetCommandLineW(), L"--uninstall") != nullptr) {
        RunUninstall();
        CoUninitialize();
        return 0;
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = InstallerWndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(RGB(245, 247, 252));
    wc.lpszClassName = L"NotificationsYou3InstallerClass";
    RegisterClassExW(&wc);

    InstallerState st{};
    const int winW = 516, winH = 424;
    int sx = (GetSystemMetrics(SM_CXSCREEN) - winW) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - winH) / 2;

    HWND hwnd = CreateWindowExW(
        0,
        wc.lpszClassName,
        L"\x0423\x0441\x0442\x0430\x043D\x043E\x0432\x043A\x0430 \x2014 NotificationsYou3 v1.2.1",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        sx, sy, winW, winH,
        nullptr, nullptr, hInst, &st
    );

    ShowWindow(hwnd, SW_SHOWDEFAULT);
    UpdateWindow(hwnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    CoUninitialize();
    return 0;
}