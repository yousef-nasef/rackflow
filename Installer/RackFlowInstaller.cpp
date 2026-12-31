#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <commctrl.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shellapi.h>

#include <string>
#include <vector>

#include "resource.h"

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "uuid.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")

namespace
{

constexpr int IDC_CHK_VST3       = 1001;
constexpr int IDC_CHK_STANDALONE = 1002;
constexpr int IDC_BTN_INSTALL    = 1003;
constexpr int IDC_BTN_HELP       = 1004;
constexpr int IDC_BTN_CLOSE      = 1005;
constexpr int IDC_EDIT_LOG       = 1006;

// Dark modern studio palette matching RackFlow
constexpr COLORREF COL_BG        = RGB(15, 17, 22);
constexpr COLORREF COL_HEADER    = RGB(20, 24, 33);
constexpr COLORREF COL_CARD      = RGB(26, 30, 41);
constexpr COLORREF COL_ACCENT    = RGB(56, 189, 248);
constexpr COLORREF COL_TEXT      = RGB(241, 245, 249);
constexpr COLORREF COL_MUTED     = RGB(148, 163, 184);

HBRUSH gBgBrush     = nullptr;
HBRUSH gCardBrush   = nullptr;
HFONT  gTitleFont   = nullptr;
HFONT  gSubFont     = nullptr;
HFONT  gUiFont      = nullptr;
HFONT  gBoldFont    = nullptr;
HFONT  gLogFont     = nullptr;

HWND gChkVst3       = nullptr;
HWND gChkStandalone = nullptr;
HWND gBtnInstall    = nullptr;
HWND gBtnHelp       = nullptr;
HWND gBtnClose      = nullptr;
HWND gEditLog       = nullptr;

std::wstring getEnvVar(const wchar_t* name)
{
    DWORD needed = GetEnvironmentVariableW(name, nullptr, 0);
    if (needed == 0)
        return {};
    std::wstring val(needed, L'\0');
    DWORD got = GetEnvironmentVariableW(name, &val[0], needed);
    if (got == 0)
        return {};
    val.resize(got);
    return val;
}

std::wstring getKnownFolder(REFKNOWNFOLDERID id)
{
    PWSTR path = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &path)) && path != nullptr)
    {
        std::wstring result(path);
        CoTaskMemFree(path);
        return result;
    }
    return {};
}

bool ensureDirectoryRecursive(const std::wstring& path)
{
    if (path.empty())
        return false;
    int res = SHCreateDirectoryExW(nullptr, path.c_str(), nullptr);
    return res == ERROR_SUCCESS || res == ERROR_ALREADY_EXISTS || res == ERROR_FILE_EXISTS;
}

std::wstring joinPath(const std::wstring& a, const std::wstring& b)
{
    if (a.empty()) return b;
    if (a.back() == L'\\' || a.back() == L'/')
        return a + b;
    return a + L"\\" + b;
}

bool extractResourceToFile(HINSTANCE hInst, int resId, const std::wstring& outPath, DWORD& errOut)
{
    errOut = 0;
    HRSRC hRes = FindResourceW(hInst, MAKEINTRESOURCEW(resId), RT_RCDATA);
    if (!hRes)
    {
        errOut = GetLastError();
        return false;
    }

    HGLOBAL hData = LoadResource(hInst, hRes);
    if (!hData)
    {
        errOut = GetLastError();
        return false;
    }

    DWORD size = SizeofResource(hInst, hRes);
    const void* ptr = LockResource(hData);
    if (!ptr || size == 0)
    {
        errOut = ERROR_INVALID_DATA;
        return false;
    }

    HANDLE hFile = CreateFileW(outPath.c_str(), GENERIC_WRITE, 0, nullptr,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE)
    {
        errOut = GetLastError();
        return false;
    }

    DWORD totalWritten = 0;
    const BYTE* bytes = static_cast<const BYTE*>(ptr);
    bool ok = true;
    while (totalWritten < size)
    {
        DWORD chunk = size - totalWritten;
        DWORD written = 0;
        if (!WriteFile(hFile, bytes + totalWritten, chunk, &written, nullptr) || written == 0)
        {
            errOut = GetLastError();
            ok = false;
            break;
        }
        totalWritten += written;
    }

    CloseHandle(hFile);
    return ok;
}

bool installVst3Bundle(HINSTANCE hInst, const std::wstring& vst3RootDir, DWORD& errOut)
{
    const std::wstring bundleDir = joinPath(vst3RootDir, L"RackFlow.vst3");
    const std::wstring binDir    = joinPath(bundleDir, L"Contents\\x86_64-win");
    const std::wstring resDir    = joinPath(bundleDir, L"Contents\\Resources");

    if (!ensureDirectoryRecursive(binDir))
    {
        errOut = GetLastError();
        if (errOut == 0) errOut = ERROR_ACCESS_DENIED;
        return false;
    }
    if (!ensureDirectoryRecursive(resDir))
    {
        errOut = GetLastError();
        if (errOut == 0) errOut = ERROR_ACCESS_DENIED;
        return false;
    }

    const std::wstring binPath = joinPath(binDir, L"RackFlow.vst3");
    const std::wstring infoPath = joinPath(resDir, L"moduleinfo.json");

    if (!extractResourceToFile(hInst, IDR_VST3_BINARY, binPath, errOut))
        return false;
    if (!extractResourceToFile(hInst, IDR_VST3_MODULEINFO, infoPath, errOut))
        return false;

    return true;
}

bool createDesktopShortcut(const std::wstring& targetExe, const std::wstring& workDir)
{
    std::wstring desktop = getKnownFolder(FOLDERID_Desktop);
    if (desktop.empty())
        return false;

    const std::wstring lnkPath = joinPath(desktop, L"RackFlow.lnk");
    IShellLinkW* pLink = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_IShellLinkW, reinterpret_cast<void**>(&pLink));
    if (FAILED(hr) || !pLink)
        return false;

    pLink->SetPath(targetExe.c_str());
    pLink->SetWorkingDirectory(workDir.c_str());
    pLink->SetDescription(L"RackFlow VST3 Effect Rack (Standalone)");

    IPersistFile* pPersist = nullptr;
    hr = pLink->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&pPersist));
    bool saved = false;
    if (SUCCEEDED(hr) && pPersist)
    {
        saved = SUCCEEDED(pPersist->Save(lnkPath.c_str(), TRUE));
        pPersist->Release();
    }
    pLink->Release();
    return saved;
}

void appendLog(const std::wstring& line)
{
    if (!gEditLog)
        return;
    int len = GetWindowTextLengthW(gEditLog);
    SendMessageW(gEditLog, EM_SETSEL, len, len);
    std::wstring withNl = line + L"\r\n";
    SendMessageW(gEditLog, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(withNl.c_str()));
}

void setLogText(const std::wstring& text)
{
    if (gEditLog)
        SetWindowTextW(gEditLog, text.c_str());
}

std::wstring getSelfExePath()
{
    wchar_t buf[MAX_PATH * 2]{};
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH * 2);
    return std::wstring(buf, n);
}

void runElevatedSystemVst3Install(HWND hwnd)
{
    std::wstring self = getSelfExePath();
    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.fMask  = SEE_MASK_NOCLOSEPROCESS;
    sei.hwnd   = hwnd;
    sei.lpVerb = L"runas";
    sei.lpFile = self.c_str();
    sei.lpParameters = L"--install-system-vst3";
    sei.nShow  = SW_HIDE;

    if (ShellExecuteExW(&sei))
    {
        if (sei.hProcess)
        {
            WaitForSingleObject(sei.hProcess, 30000);
            DWORD code = 1;
            GetExitCodeProcess(sei.hProcess, &code);
            CloseHandle(sei.hProcess);
            if (code == 0)
                appendLog(L"[OK] System VST3 installed: C:\\Program Files\\Common Files\\VST3\\RackFlow.vst3");
            else
                appendLog(L"[WARN] System VST3 elevated install returned error code.");
        }
    }
    else
    {
        appendLog(L"[INFO] Skipped system VST3 folder (elevation declined). Per-user VST3 is already installed.");
    }
}

void showFlInstructions(HWND hwnd)
{
    MessageBoxW(
        hwnd,
        L"How to load RackFlow in FL Studio:\n\n"
        L"1. Open FL Studio.\n"
        L"2. Go to Options -> Manage Plugins.\n"
        L"3. Click 'Find installed plugins'.\n"
        L"4. Search for 'RackFlow' and star it as a favorite.\n"
        L"5. Load RackFlow into any Mixer FX slot.\n"
        L"6. Inside RackFlow, click 'Scan VST3' -> 'Quick Scan' to load all your VST3 plugins!\n",
        L"RackFlow - FL Studio Setup",
        MB_OK | MB_ICONINFORMATION);
}

void performInstall(HWND hwnd)
{
    HINSTANCE hInst = GetModuleHandleW(nullptr);
    const bool doVst3 = (SendMessageW(gChkVst3, BM_GETCHECK, 0, 0) == BST_CHECKED);
    const bool doStandalone = (SendMessageW(gChkStandalone, BM_GETCHECK, 0, 0) == BST_CHECKED);

    if (!doVst3 && !doStandalone)
    {
        MessageBoxW(hwnd, L"Please select at least one component to install.",
                    L"RackFlow Setup", MB_OK | MB_ICONWARNING);
        return;
    }

    EnableWindow(gBtnInstall, FALSE);
    setLogText(L"Installing RackFlow v1.0.0...\r\n");

    std::wstring localAppData = getEnvVar(L"LOCALAPPDATA");
    if (localAppData.empty())
        localAppData = getKnownFolder(FOLDERID_LocalAppData);

    bool anySuccess = false;
    bool allRequestedOk = true;

    if (doVst3)
    {
        DWORD err = 0;
        const std::wstring userVst3Root = joinPath(localAppData, L"Programs\\Common\\VST3");
        if (installVst3Bundle(hInst, userVst3Root, err))
        {
            appendLog(L"[OK] User VST3 installed: " + joinPath(userVst3Root, L"RackFlow.vst3"));
            anySuccess = true;
        }
        else
        {
            appendLog(L"[ERROR] Failed installing user VST3 (code " + std::to_wstring(err) + L")");
            allRequestedOk = false;
        }

        // Also attempt system-wide Common Files\VST3 (used by many Windows DAWs & older FL configs)
        const std::wstring sysVst3Root = L"C:\\Program Files\\Common Files\\VST3";
        DWORD sysErr = 0;
        if (installVst3Bundle(hInst, sysVst3Root, sysErr))
        {
            appendLog(L"[OK] System VST3 installed: C:\\Program Files\\Common Files\\VST3\\RackFlow.vst3");
        }
        else if (sysErr == ERROR_ACCESS_DENIED)
        {
            int choice = MessageBoxW(
                hwnd,
                L"RackFlow VST3 is installed for your user account.\n\n"
                L"Would you also like to install it system-wide into:\n"
                L"C:\\Program Files\\Common Files\\VST3\\RackFlow.vst3 ?\n"
                L"(Recommended if FL Studio only scans Program Files)",
                L"RackFlow Setup - Administrator Permission",
                MB_YESNO | MB_ICONQUESTION);
            if (choice == IDYES)
                runElevatedSystemVst3Install(hwnd);
            else
                appendLog(L"[INFO] Skipped system VST3 folder (user VST3 is ready for FL Studio).");
        }
        else
        {
            appendLog(L"[INFO] Could not write to C:\\Program Files\\Common Files\\VST3 (code " +
                      std::to_wstring(sysErr) + L"). User VST3 is still ready.");
        }
    }

    if (doStandalone)
    {
        const std::wstring appDir = joinPath(localAppData, L"Programs\\RackFlow");
        const std::wstring exePath = joinPath(appDir, L"RackFlow.exe");
        DWORD err = 0;
        if (ensureDirectoryRecursive(appDir) &&
            extractResourceToFile(hInst, IDR_STANDALONE_EXE, exePath, err))
        {
            appendLog(L"[OK] Standalone installed: " + exePath);
            if (createDesktopShortcut(exePath, appDir))
                appendLog(L"[OK] Desktop shortcut created: RackFlow.lnk");
            else
                appendLog(L"[WARN] Could not create Desktop shortcut.");
            anySuccess = true;
        }
        else
        {
            if (err == 0) err = GetLastError();
            appendLog(L"[ERROR] Failed installing Standalone EXE (code " + std::to_wstring(err) + L")");
            allRequestedOk = false;
        }
    }

    appendLog(L"");
    if (anySuccess && allRequestedOk)
    {
        appendLog(L"Done! Open FL Studio -> Options -> Manage Plugins -> Find installed plugins.");
        SetWindowTextW(gBtnInstall, L"Reinstall");
        EnableWindow(gBtnInstall, TRUE);
        MessageBoxW(
            hwnd,
            L"RackFlow v1.0.0 installed successfully!\n\n"
            L"Next steps in FL Studio:\n"
            L"1. Options -> Manage Plugins -> Find installed plugins\n"
            L"2. Load 'RackFlow' into any Mixer FX slot\n"
            L"3. Click 'Scan VST3' -> 'Quick Scan' inside RackFlow",
            L"RackFlow Setup Complete",
            MB_OK | MB_ICONINFORMATION);
    }
    else
    {
        appendLog(L"Finished with warnings/errors. Check messages above.");
        EnableWindow(gBtnInstall, TRUE);
    }
}

void initFonts()
{
    gTitleFont = CreateFontW(-24, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    gSubFont = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                           DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                           CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    gUiFont = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                          DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                          CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    gBoldFont = CreateFontW(-14, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    gLogFont = CreateFontW(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                           DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                           CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
}

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_CREATE:
    {
        gBgBrush   = CreateSolidBrush(COL_BG);
        gCardBrush = CreateSolidBrush(COL_CARD);
        initFonts();

        gChkVst3 = CreateWindowExW(0, L"BUTTON",
            L"Install VST3 Plugin for FL Studio (RackFlow.vst3)",
            WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
            28, 108, 480, 26, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CHK_VST3)), nullptr, nullptr);
        SendMessageW(gChkVst3, WM_SETFONT, reinterpret_cast<WPARAM>(gUiFont), TRUE);
        SendMessageW(gChkVst3, BM_SETCHECK, BST_CHECKED, 0);

        gChkStandalone = CreateWindowExW(0, L"BUTTON",
            L"Install Standalone App (RackFlow.exe) + Desktop Shortcut",
            WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
            28, 140, 480, 26, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CHK_STANDALONE)), nullptr, nullptr);
        SendMessageW(gChkStandalone, WM_SETFONT, reinterpret_cast<WPARAM>(gUiFont), TRUE);
        SendMessageW(gChkStandalone, BM_SETCHECK, BST_CHECKED, 0);

        gEditLog = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT",
            L"Ready to install RackFlow v1.0.0.\r\n"
            L"Click 'Install RackFlow' to extract VST3 & Standalone automatically.\r\n\r\n"
            L"FL Studio VST3 target:\r\n"
            L"  %LOCALAPPDATA%\\Programs\\Common\\VST3\\RackFlow.vst3\r\n"
            L"  C:\\Program Files\\Common Files\\VST3\\RackFlow.vst3",
            WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
            24, 184, 512, 132, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_EDIT_LOG)), nullptr, nullptr);
        SendMessageW(gEditLog, WM_SETFONT, reinterpret_cast<WPARAM>(gLogFont), TRUE);

        gBtnInstall = CreateWindowExW(0, L"BUTTON", L"Install RackFlow",
            WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
            24, 334, 190, 38, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_BTN_INSTALL)), nullptr, nullptr);
        SendMessageW(gBtnInstall, WM_SETFONT, reinterpret_cast<WPARAM>(gBoldFont), TRUE);

        gBtnHelp = CreateWindowExW(0, L"BUTTON", L"FL Studio Instructions",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            228, 334, 182, 38, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_BTN_HELP)), nullptr, nullptr);
        SendMessageW(gBtnHelp, WM_SETFONT, reinterpret_cast<WPARAM>(gUiFont), TRUE);

        gBtnClose = CreateWindowExW(0, L"BUTTON", L"Close",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            424, 334, 112, 38, hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_BTN_CLOSE)), nullptr, nullptr);
        SendMessageW(gBtnClose, WM_SETFONT, reinterpret_cast<WPARAM>(gUiFont), TRUE);
        return 0;
    }

    case WM_ERASEBKGND:
    {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        RECT rc;
        GetClientRect(hwnd, &rc);
        FillRect(hdc, &rc, gBgBrush);
        return 1;
    }

    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);

        RECT rc;
        GetClientRect(hwnd, &rc);

        // Header banner
        RECT headerRect{ 0, 0, rc.right, 86 };
        HBRUSH hHead = CreateSolidBrush(COL_HEADER);
        FillRect(hdc, &headerRect, hHead);
        DeleteObject(hHead);

        // Left cyan accent bar
        RECT accentBar{ 24, 22, 30, 64 };
        HBRUSH hAcc = CreateSolidBrush(COL_ACCENT);
        FillRect(hdc, &accentBar, hAcc);

        // Header bottom separator line
        RECT sep{ 0, 86, rc.right, 88 };
        FillRect(hdc, &sep, hAcc);
        DeleteObject(hAcc);

        SetBkMode(hdc, TRANSPARENT);
        SelectObject(hdc, gTitleFont);
        SetTextColor(hdc, COL_TEXT);
        RECT titleRc{ 42, 18, rc.right - 20, 50 };
        DrawTextW(hdc, L"RackFlow v1.0.0 Setup", -1, &titleRc, DT_LEFT | DT_SINGLELINE);

        SelectObject(hdc, gSubFont);
        SetTextColor(hdc, COL_MUTED);
        RECT subRc{ 42, 48, rc.right - 20, 72 };
        DrawTextW(hdc, L"VST3 Effect Rack for FL Studio & Windows x64 DAWs", -1, &subRc, DT_LEFT | DT_SINGLELINE);

        // Subtle card frame around checkboxes
        RECT cardRc{ 24, 100, rc.right - 24, 174 };
        FillRect(hdc, &cardRc, gCardBrush);

        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_CTLCOLORSTATIC:
    {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        HWND ctrl = reinterpret_cast<HWND>(lParam);
        if (ctrl == gChkVst3 || ctrl == gChkStandalone)
        {
            SetTextColor(hdc, COL_TEXT);
            SetBkColor(hdc, COL_CARD);
            return reinterpret_cast<INT_PTR>(gCardBrush);
        }
        if (ctrl == gEditLog)
        {
            SetTextColor(hdc, COL_TEXT);
            SetBkColor(hdc, COL_HEADER);
            return reinterpret_cast<INT_PTR>(gCardBrush);
        }
        SetTextColor(hdc, COL_TEXT);
        SetBkColor(hdc, COL_BG);
        return reinterpret_cast<INT_PTR>(gBgBrush);
    }

    case WM_COMMAND:
    {
        const int id = LOWORD(wParam);
        if (id == IDC_BTN_INSTALL)
            performInstall(hwnd);
        else if (id == IDC_BTN_HELP)
            showFlInstructions(hwnd);
        else if (id == IDC_BTN_CLOSE)
            PostQuitMessage(0);
        return 0;
    }

    case WM_DESTROY:
        if (gBgBrush)   DeleteObject(gBgBrush);
        if (gCardBrush) DeleteObject(gCardBrush);
        if (gTitleFont) DeleteObject(gTitleFont);
        if (gSubFont)   DeleteObject(gSubFont);
        if (gUiFont)    DeleteObject(gUiFont);
        if (gBoldFont)  DeleteObject(gBoldFont);
        if (gLogFont)   DeleteObject(gLogFont);
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int handleCliArgs(HINSTANCE hInst)
{
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv)
        return -1;

    int result = -1; // -1 means run GUI
    if (argc >= 2)
    {
        std::wstring arg1(argv[1]);
        if (arg1 == L"--install-system-vst3")
        {
            DWORD err = 0;
            result = installVst3Bundle(hInst, L"C:\\Program Files\\Common Files\\VST3", err) ? 0 : 1;
        }
        else if (arg1 == L"--test-extract" && argc >= 3)
        {
            std::wstring targetDir(argv[2]);
            DWORD err = 0;
            bool ok = ensureDirectoryRecursive(targetDir) &&
                      installVst3Bundle(hInst, targetDir, err) &&
                      extractResourceToFile(hInst, IDR_STANDALONE_EXE,
                                            joinPath(targetDir, L"RackFlow.exe"), err);
            result = ok ? 0 : 1;
        }
    }

    LocalFree(argv);
    return result;
}

} // namespace

int APIENTRY wWinMain(HINSTANCE hInstance, HINSTANCE, LPWSTR, int nCmdShow)
{
    int cliResult = handleCliArgs(hInstance);
    if (cliResult >= 0)
        return cliResult;

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    InitCommonControls();

    const wchar_t* className = L"RackFlowSetupWindowClass";
    WNDCLASSEXW wc{};
    wc.cbSize        = sizeof(wc);
    wc.lpfnWndProc   = wndProc;
    wc.hInstance     = hInstance;
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon         = LoadIconW(nullptr, IDI_APPLICATION);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = className;
    RegisterClassExW(&wc);

    const int winW = 576;
    const int winH = 428;
    const int sx = (GetSystemMetrics(SM_CXSCREEN) - winW) / 2;
    const int sy = (GetSystemMetrics(SM_CYSCREEN) - winH) / 2;

    HWND hwnd = CreateWindowExW(
        0, className,
        L"RackFlow v1.0.0 Setup — VST3 Effect Rack",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        sx, sy, winW, winH,
        nullptr, nullptr, hInstance, nullptr);

    if (!hwnd)
    {
        CoUninitialize();
        return 1;
    }

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        if (!IsDialogMessageW(hwnd, &msg))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    CoUninitialize();
    return static_cast<int>(msg.wParam);
}
