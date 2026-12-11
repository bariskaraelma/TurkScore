// SPDX-License-Identifier: GPL-3.0-only
//
// TurkScore başlatıcısı: the TurkScore.exe at the top of the Windows zip (the user asked, 2026-12-11).
// It starts App\TurkScore\bin\TurkScore.exe next to itself and passes its arguments on (a score
// dropped on it opens). A .lnk shortcut cannot do this: it keeps the absolute path of the folder it
// was made in, so on another computer it failed ("hiç açmadı"), and on the packing computer it
// opened an older TurkScore left in that folder.
//
// Build: makam\paket\baslatici\derle_baslatici.bat (cl, no Qt).

#define WIN32_LEAN_AND_MEAN
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>

#include <string>

namespace {
const wchar_t* const PROGRAM = L"App\\TurkScore\\bin\\TurkScore.exe";

std::wstring folderOfThisExe()
{
    std::wstring path(MAX_PATH, L'\0');
    for (;;) {
        const DWORD n = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        if (n == 0) {
            return {};
        }
        if (n < path.size()) {
            path.resize(n);
            break;
        }
        path.resize(path.size() * 2);
    }
    const size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring() : path.substr(0, slash + 1);
}

// The command line after this program's own name, as it was given
std::wstring argumentsAfterProgram()
{
    const wchar_t* p = GetCommandLineW();
    if (*p == L'"') {
        ++p;
        while (*p && *p != L'"') {
            ++p;
        }
        if (*p == L'"') {
            ++p;
        }
    } else {
        while (*p && *p != L' ' && *p != L'\t') {
            ++p;
        }
    }
    while (*p == L' ' || *p == L'\t') {
        ++p;
    }
    return p;
}
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    const std::wstring folder = folderOfThisExe();
    const std::wstring exe = folder + PROGRAM;

    if (GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES) {
        MessageBoxW(nullptr,
                    L"TurkScore programı bulunamadı.\n\n"
                    L"Zip dosyasını önce bir klasöre tamamen çıkarın (zip'in içinden açmayın), "
                    L"sonra çıkan TurkScore klasöründeki TurkScore'a çift tıklayın.",
                    L"TurkScore", MB_OK | MB_ICONWARNING);
        return 1;
    }

    const std::wstring binFolder = exe.substr(0, exe.find_last_of(L'\\'));
    std::wstring commandLine = L"\"" + exe + L"\"";
    const std::wstring args = argumentsAfterProgram();
    if (!args.empty()) {
        commandLine += L" " + args;
    }

    STARTUPINFOW si {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi {};
    if (!CreateProcessW(exe.c_str(), commandLine.data(), nullptr, nullptr, FALSE, 0, nullptr,
                        binFolder.c_str(), &si, &pi)) {
        MessageBoxW(nullptr, L"TurkScore başlatılamadı.", L"TurkScore", MB_OK | MB_ICONERROR);
        return 1;
    }
    AllowSetForegroundWindow(pi.dwProcessId);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 0;
}
