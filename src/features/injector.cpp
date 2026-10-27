#include "features/injector.h"

#include <TlHelp32.h>
#include <Psapi.h>
#include <algorithm>
#include <cwctype>
#include <sstream>
#include <iomanip>
#include <vector>

#define SYSTEM_EXTENDED_HANDLE_INFORMATION 64
#define NT_STATUS_INFO_LENGTH_MISMATCH ((NTSTATUS)0xC0000004L)
#define NT_STATUS_SUCCESS ((NTSTATUS)0x00000000L)

typedef NTSTATUS(NTAPI* pfn_NtQuerySystemInformation)(ULONG information_class, PVOID information,
                                                      ULONG length, PULONG return_length);

struct system_handle_entry_ex
{
    PVOID object;
    ULONG_PTR unique_process_id;
    ULONG_PTR handle_value;
    ULONG granted_access;
    USHORT creator_back_trace_index;
    USHORT object_type_index;
    ULONG handle_attributes;
    ULONG reserved;
};

struct system_handle_information_ex
{
    ULONG_PTR number_of_handles;
    ULONG_PTR reserved;
    system_handle_entry_ex handles[1];
};

namespace dll_injector::injector
{

namespace
{

std::string wide_to_utf8(const std::wstring& w)
{
    if (w.empty())
        return {};
    const int need = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr,
                                         nullptr);
    if (need <= 0)
        return {};
    std::string s((size_t)need, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), need, nullptr, nullptr);
    return s;
}

std::wstring last_error_text()
{
    const DWORD code = GetLastError();
    LPWSTR buf = nullptr;
    const DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                                       FORMAT_MESSAGE_IGNORE_INSERTS,
                                   nullptr, code, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
                                   (LPWSTR)&buf, 0, nullptr);
    std::wstring out;
    if (n && buf)
    {
        out.assign(buf, n);
        while (!out.empty() && (out.back() == L'\r' || out.back() == L'\n'))
            out.pop_back();
    }
    if (buf)
        LocalFree(buf);

    std::wstringstream ss;
    ss << L"err " << code << L" — " << (out.empty() ? L"(no message)" : out);
    return ss.str();
}

void enable_debug_privilege()
{
    static bool attempted = false;
    if (attempted)
        return;
    attempted = true;

    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token))
        return;

    LUID luid{};
    if (LookupPrivilegeValueW(nullptr, SE_DEBUG_NAME, &luid))
    {
        TOKEN_PRIVILEGES tp{};
        tp.PrivilegeCount = 1;
        tp.Privileges[0].Luid = luid;
        tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
        AdjustTokenPrivileges(token, FALSE, &tp, sizeof(tp), nullptr, nullptr);
    }
    CloseHandle(token);
}

HANDLE find_hijacked_handle(DWORD target_pid)
{
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (!ntdll)
        return nullptr;

    const auto query =
        reinterpret_cast<pfn_NtQuerySystemInformation>(GetProcAddress(ntdll, "NtQuerySystemInformation"));
    if (!query)
        return nullptr;

    ULONG buffer_size = 0x10000;
    PVOID buffer = nullptr;
    NTSTATUS status;
    for (;;)
    {
        buffer = malloc(buffer_size);
        if (!buffer)
            return nullptr;
        status = query(SYSTEM_EXTENDED_HANDLE_INFORMATION, buffer, buffer_size, nullptr);
        if (status == NT_STATUS_SUCCESS)
            break;
        free(buffer);
        if (status != NT_STATUS_INFO_LENGTH_MISMATCH)
            return nullptr;
        buffer_size *= 2;
    }

    const auto info = reinterpret_cast<system_handle_information_ex*>(buffer);
    HANDLE result = nullptr;
    const DWORD current_pid = GetCurrentProcessId();

    for (ULONG_PTR i = 0; i < info->number_of_handles; i++)
    {
        const system_handle_entry_ex& entry = info->handles[i];

        if (static_cast<DWORD>(entry.unique_process_id) == current_pid)
            continue;
        if ((entry.granted_access & PROCESS_VM_OPERATION) == 0)
            continue;

        const HANDLE owner =
            OpenProcess(PROCESS_DUP_HANDLE, FALSE, static_cast<DWORD>(entry.unique_process_id));
        if (!owner)
            continue;

        HANDLE dup = nullptr;
        if (DuplicateHandle(owner, reinterpret_cast<HANDLE>(entry.handle_value),
                            GetCurrentProcess(), &dup, 0, FALSE, DUPLICATE_SAME_ACCESS))
        {
            if (GetProcessId(dup) == target_pid)
            {
                void* probe = VirtualAllocEx(dup, nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE,
                                             PAGE_READWRITE);
                if (probe)
                {
                    VirtualFreeEx(dup, probe, 0, MEM_RELEASE);
                    result = dup;
                    CloseHandle(owner);
                    break;
                }
            }
            CloseHandle(dup);
        }
        CloseHandle(owner);
    }

    free(buffer);
    return result;
}

}

bool arch_is_wow64(HANDLE process, bool& out_wow)
{
    out_wow = false;
    BOOL wow = FALSE;
    if (!IsWow64Process(process, &wow))
        return false;
    out_wow = (wow != FALSE);
    return true;
}

std::vector<proc_entry> enumerate()
{
    std::vector<proc_entry> list;

    const HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE)
        return list;

    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);

    if (Process32FirstW(snap, &pe))
    {
        do
        {
            proc_entry e;
            e.pid = pe.th32ProcessID;
            e.name = pe.szExeFile;
            e.utf8_name = wide_to_utf8(e.name);

            const HANDLE h =
                OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, e.pid);
            if (h)
            {
                wchar_t path[1024];
                DWORD len = ARRAYSIZE(path);
                if (QueryFullProcessImageNameW(h, 0, path, &len))
                    e.utf8_path = wide_to_utf8(std::wstring(path, len));

                bool wow = false;
                if (arch_is_wow64(h, wow))
                    e.bit64 = !wow;
                else
                    e.bit64 = true;

                CloseHandle(h);
            }

            list.push_back(std::move(e));
        } while (Process32NextW(snap, &pe));
    }

    CloseHandle(snap);

    std::stable_sort(list.begin(), list.end(), [](const proc_entry& a, const proc_entry& b) {
        const size_t n = (std::min)(a.name.size(), b.name.size());
        for (size_t i = 0; i < n; i++)
        {
            const wchar_t ca = (wchar_t)std::towlower(a.name[i]);
            const wchar_t cb = (wchar_t)std::towlower(b.name[i]);
            if (ca != cb)
                return ca < cb;
        }
        if (a.name.size() != b.name.size())
            return a.name.size() < b.name.size();
        return a.pid < b.pid;
    });

    return list;
}

inject_result inject(DWORD pid, const std::wstring& dll_path_utf16, bool allow_hijack)
{
    inject_result res{};

    enable_debug_privilege();

    if (dll_path_utf16.empty())
    {
        res.error = L"dll path empty";
        return res;
    }

    const DWORD attr = GetFileAttributesW(dll_path_utf16.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES)
    {
        res.error = L"file not found: " + dll_path_utf16;
        return res;
    }
    if (attr & FILE_ATTRIBUTE_DIRECTORY)
    {
        res.error = L"path is a directory";
        return res;
    }

    wchar_t full[MAX_PATH];
    const DWORD n = GetFullPathNameW(dll_path_utf16.c_str(), ARRAYSIZE(full), full, nullptr);
    if (n == 0 || n >= ARRAYSIZE(full))
    {
        res.error = L"could not resolve absolute path";
        return res;
    }
    std::wstring target_path(full, n);

    const DWORD required_access = PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION |
                                  PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ;

    HANDLE h = nullptr;
    if (allow_hijack)
    {
        h = find_hijacked_handle(pid);
        if (h)
            res.handle_hijacked = true;
    }
    else
    {
        h = OpenProcess(required_access, FALSE, pid);
    }

    if (!h)
    {
        if (allow_hijack)
        {
            res.error = L"handle hijack failed: no process currently holds a full-rights "
                        L"handle to HD-Player. Launch the target and retry, or run the "
                        L"injector as Administrator.";
        }
        else
        {
            const DWORD code = GetLastError();
            res.error = L"OpenProcess: " + last_error_text();
            if (code == ERROR_ACCESS_DENIED)
                res.error += L" — target is protected/elevated; run the injector as Administrator";
            else if (code == ERROR_BAD_EXE_FORMAT)
                res.error += L" — bitness mismatch between injector and target";
        }
        return res;
    }

    bool self_wow = false;
    bool target_wow = false;
    arch_is_wow64(GetCurrentProcess(), self_wow);
    arch_is_wow64(h, target_wow);
    if (self_wow != target_wow)
    {
        res.error = L"bitness mismatch (injector " + std::wstring(self_wow ? L"x86" : L"x64") +
                    L", target " + std::wstring(target_wow ? L"x86" : L"x64") +
                    L") — use a matching injector build";
        CloseHandle(h);
        return res;
    }

    const SIZE_T bytes = (target_path.size() + 1) * sizeof(wchar_t);
    void* remote =
        VirtualAllocEx(h, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remote)
    {
        res.error = L"VirtualAllocEx: " + last_error_text();
        CloseHandle(h);
        return res;
    }

    if (!WriteProcessMemory(h, remote, target_path.c_str(), bytes, nullptr))
    {
        res.error = L"WriteProcessMemory: " + last_error_text();
        VirtualFreeEx(h, remote, 0, MEM_RELEASE);
        CloseHandle(h);
        return res;
    }

    const HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
    if (!k32)
    {
        res.error = L"GetModuleHandle(kernel32) failed";
        VirtualFreeEx(h, remote, 0, MEM_RELEASE);
        CloseHandle(h);
        return res;
    }

    const FARPROC load_addr = GetProcAddress(k32, "LoadLibraryW");
    if (!load_addr)
    {
        res.error = L"GetProcAddress(LoadLibraryW) failed";
        VirtualFreeEx(h, remote, 0, MEM_RELEASE);
        CloseHandle(h);
        return res;
    }

    const HANDLE thread = CreateRemoteThread(
        h, nullptr, 0, reinterpret_cast<LPTHREAD_START_ROUTINE>(load_addr), remote, 0, nullptr);
    if (!thread)
    {
        res.error = L"CreateRemoteThread: " + last_error_text();
        VirtualFreeEx(h, remote, 0, MEM_RELEASE);
        CloseHandle(h);
        return res;
    }

    WaitForSingleObject(thread, INFINITE);

    DWORD exit_code = 0;
    GetExitCodeThread(thread, &exit_code);
    res.exit_code = exit_code;

    CloseHandle(thread);
    VirtualFreeEx(h, remote, 0, MEM_RELEASE);
    CloseHandle(h);

    if (exit_code == 0)
    {
        res.error = L"LoadLibraryW in target returned NULL (DLL refused to load — missing deps, "
                    L"bitness, or AV block)";
        return res;
    }

    res.ok = true;
    res.remote_module = reinterpret_cast<HMODULE>(static_cast<uintptr_t>(exit_code));
    return res;
}

}

