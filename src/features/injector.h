#pragma once

#include <string>
#include <vector>
#include <windows.h>

namespace dll_injector::injector
{

struct proc_entry
{
    DWORD pid = 0;
    std::wstring name;
    std::string utf8_name;
    std::string utf8_path;
    bool bit64 = false;
};

std::vector<proc_entry> enumerate();

struct inject_result
{
    bool ok = false;
    std::wstring error;
    HMODULE remote_module = nullptr;
    DWORD exit_code = 0;
    bool handle_hijacked = false;
};

inject_result inject(DWORD pid, const std::wstring& dll_path_utf16, bool allow_hijack = false);

bool arch_is_wow64(HANDLE process, bool& out_wow);
}

