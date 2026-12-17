#pragma once

bool startGuard() {
    WCHAR path[MAX_PATH], command[MAX_PATH + 64];
    if (GetModuleFileNameW(nullptr, path, MAX_PATH) >= MAX_PATH) return false;
    WCHAR* file = wcsrchr(path,L'\\');
    if (!file || file-path+16 >= MAX_PATH) return false;
    wcscpy_s(file+1,MAX_PATH-(file+1-path),L"qDockGuard.exe");
    swprintf_s(command, L"\"%ls\" %lu", path, GetCurrentProcessId());
    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(path, command, nullptr, nullptr, FALSE, 0,
                        nullptr, nullptr, &startup, &process)) return false;
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}
