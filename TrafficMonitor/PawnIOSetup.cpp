// The full build runs elevated. Execute only the pinned official installer,
// from a fresh, protected location, after explicit consent in PawnIOPrompt.
#ifndef WITHOUT_TEMPERATURE
#include "PawnIO.h"
#include <commctrl.h>
#include <objbase.h>
#include <sddl.h>
#include <wincrypt.h>
#include <future>
#include <string>

namespace PawnIO
{
    static State Registration(LONG serviceError, LONG native, LONG wow)
    {
        if (!serviceError || !native || !wow) return State::Installed;
        auto missing = [](LONG code) {
            return code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND;
        };
        return missing(serviceError) && missing(native) && missing(wow) ? State::Missing : State::Unknown;
    }

    State Detect()
    {
        SC_HANDLE manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
        if (!manager) return State::Unknown;
        SC_HANDLE service = OpenServiceW(manager, L"PawnIO", SERVICE_QUERY_STATUS);
        const DWORD error = GetLastError();
        CloseServiceHandle(manager);
        if (service)
        {
            SERVICE_STATUS status{};
            bool running = QueryServiceStatus(service, &status) && status.dwCurrentState == SERVICE_RUNNING;
            CloseServiceHandle(service);
            return running ? State::Running : State::Installed;
        }
        if (error != ERROR_SERVICE_DOES_NOT_EXIST) return State::Unknown;
        auto check = [](const wchar_t* name, REGSAM view) {
            HKEY key{};
            LONG result = RegOpenKeyExW(HKEY_LOCAL_MACHINE, name, 0, KEY_QUERY_VALUE | view, &key);
            if (result == ERROR_SUCCESS) RegCloseKey(key);
            return result;
        };
        constexpr auto uninstall = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\PawnIO";
        return Registration(check(L"SYSTEM\\CurrentControlSet\\Services\\PawnIO", 0),
                            check(uninstall, KEY_WOW64_64KEY), check(uninstall, KEY_WOW64_32KEY));
    }

    namespace
    {
        struct Handle
        {
            HANDLE value;
            ~Handle() { if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value); }
        };

        struct Sha256
        {
            HCRYPTPROV provider{};
            HCRYPTHASH hash{};
            ~Sha256()
            {
                if (hash) CryptDestroyHash(hash);
                if (provider) CryptReleaseContext(provider, 0);
            }
        };

        // Hash the exact stream written to the private file, not a path
        // which a different process could swap between checks.
        DWORD CopyVerified(const wchar_t* source, const wchar_t* destination)
        {
            Handle input{ CreateFileW(source, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                      FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_SEQUENTIAL_SCAN, nullptr) };
            if (input.value == INVALID_HANDLE_VALUE) return GetLastError();
            LARGE_INTEGER size{};
            if (!GetFileSizeEx(input.value, &size)) return GetLastError();
            if (size.QuadPart != 3410960) return ERROR_INVALID_IMAGE_HASH;
            Handle output{ CreateFileW(destination, GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                       FILE_ATTRIBUTE_NORMAL, nullptr) };
            if (output.value == INVALID_HANDLE_VALUE) return GetLastError();
            Sha256 sha;
            if (!CryptAcquireContextW(&sha.provider, nullptr, MS_ENH_RSA_AES_PROV_W, PROV_RSA_AES, CRYPT_VERIFYCONTEXT) ||
                !CryptCreateHash(sha.provider, CALG_SHA_256, 0, 0, &sha.hash)) return GetLastError();
            BYTE buffer[32768];
            for (;;)
            {
                DWORD read{}, written{};
                if (!ReadFile(input.value, buffer, sizeof buffer, &read, nullptr)) return GetLastError();
                if (!read) break;
                if (!CryptHashData(sha.hash, buffer, read, 0) ||
                    !WriteFile(output.value, buffer, read, &written, nullptr)) return GetLastError();
                if (written != read) return ERROR_WRITE_FAULT;
            }
            // namazso/PawnIO.Setup 2.2.0, Authenticode verified during build and packaging.
            constexpr BYTE expected[] = {
                0x1f,0x51,0x9a,0x22,0xe4,0x71,0x87,0xf7,0x0a,0x13,0x79,0xa4,0x8c,0xa6,0x04,0x98,
                0x1c,0x4f,0xcf,0x69,0x4f,0x4e,0x65,0xb7,0x34,0xaa,0xa7,0x4a,0x9f,0xba,0x30,0x32
            };
            BYTE digest[sizeof expected];
            DWORD length = sizeof digest;
            if (!CryptGetHashParam(sha.hash, HP_HASHVAL, digest, &length, 0)) return GetLastError();
            return length == sizeof expected && !memcmp(digest, expected, length) ? ERROR_SUCCESS : ERROR_INVALID_IMAGE_HASH;
        }

        struct Staging
        {
            std::wstring directory, file;
            bool created{};
            ~Staging()
            {
                if (!created) return;
                DeleteFileW(file.c_str());
                RemoveDirectoryW(directory.c_str());
            }

            DWORD Prepare(const wchar_t* source)
            {
                WCHAR windows[MAX_PATH], name[40];
                GUID guid{};
                const auto length = GetSystemWindowsDirectoryW(windows, MAX_PATH);
                if (!length || length >= MAX_PATH || FAILED(CoCreateGuid(&guid)) ||
                    !StringFromGUID2(guid, name, 40)) return ERROR_BAD_PATHNAME;
                directory = std::wstring(windows) + L"\\Temp\\TrafficMonitor-" + name;
                file = directory + L"\\PawnIO_setup.exe";
                SECURITY_ATTRIBUTES sa{ sizeof(sa) };
                if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
                        L"D:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)", SDDL_REVISION_1, &sa.lpSecurityDescriptor, nullptr))
                    return GetLastError();
                created = CreateDirectoryW(directory.c_str(), &sa) != FALSE;
                DWORD error = GetLastError();
                LocalFree(sa.lpSecurityDescriptor);
                return created ? CopyVerified(source, file.c_str()) : error;
            }

            DWORD Run() const
            {
                auto args = L"\"" + file + L"\" -install -silent";
                STARTUPINFOW start{ sizeof(start) };
                PROCESS_INFORMATION process{};
                if (!CreateProcessW(file.c_str(), args.data(), nullptr, nullptr, FALSE, 0, nullptr,
                                    directory.c_str(), &start, &process)) return GetLastError();
                CloseHandle(process.hThread);
                Handle child{ process.hProcess };
                // Never kill a driver installer, even if the OS is waiting on a reboot.
                const DWORD wait = WaitForSingleObject(child.value, 120000);
                if (wait == WAIT_TIMEOUT) return ERROR_TIMEOUT;
                DWORD code{};
                if (wait != WAIT_OBJECT_0 || !GetExitCodeProcess(child.value, &code)) return GetLastError();
                return code;
            }
        };
    }

    DWORD Install(const wchar_t* source)
    {
        Handle gate{ CreateMutexW(nullptr, FALSE, L"Global\\TrafficMonitor-PawnIO-Setup") };
        const DWORD error = GetLastError();
        if (!gate.value || error == ERROR_ALREADY_EXISTS) return error;
        Staging setup;
        if (DWORD result = setup.Prepare(source)) return result;
        return InstallIfMissing(Detect, [&] { return setup.Run(); });
    }

    // The task dialog pumps the UI while the installer runs on a worker.
    // Only this dialog's timer checks for completion, never the sample timer.
    struct Dialog
    {
        const wchar_t *busy, *source;
        DWORD (*install)(const wchar_t*);
        std::future<DWORD> work;
        DWORD result{ ERROR_CANCELLED };

        static HRESULT CALLBACK Notify(HWND window, UINT message, WPARAM button, LPARAM, LONG_PTR context)
        {
            auto& self = *reinterpret_cast<Dialog*>(context);
            try
            {
                if (message == TDN_BUTTON_CLICKED)
                {
                    if (self.work.valid()) return S_FALSE;
                    if (button != IDYES) return S_OK;
                    self.work = std::async(std::launch::async, self.install, self.source);
                    SendMessageW(window, TDM_ENABLE_BUTTON, IDYES, FALSE);
                    SendMessageW(window, TDM_ENABLE_BUTTON, IDCANCEL, FALSE);
                    SendMessageW(window, TDM_SET_ELEMENT_TEXT, TDE_MAIN_INSTRUCTION, reinterpret_cast<LPARAM>(self.busy));
                    return S_FALSE;
                }
                if (message == TDN_TIMER && self.work.valid() &&
                    self.work.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
                {
                    self.result = self.work.get();
                    SendMessageW(window, TDM_ENABLE_BUTTON, IDCANCEL, TRUE);
                    SendMessageW(window, TDM_CLICK_BUTTON, IDCANCEL, 0);
                }
            }
            catch (...)
            {
                self.result = ERROR_NOT_ENOUGH_MEMORY;
                SendMessageW(window, TDM_ENABLE_BUTTON, IDCANCEL, TRUE);
                PostMessageW(window, TDM_CLICK_BUTTON, IDCANCEL, 0);
            }
            return S_OK;
        }
    };

    DWORD Prompt::Show(HWND owner, const wchar_t* source, DWORD (*install)(const wchar_t*)) const
    {
        Dialog dialog{ busy, source, install };
        TASKDIALOG_BUTTON choices[]{ { IDYES, accept }, { IDCANCEL, skip } };
        TASKDIALOGCONFIG config{ sizeof(config) };
        config.hwndParent = owner;
        config.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_CALLBACK_TIMER;
        config.pszWindowTitle = title;
        config.pszMainIcon = TD_INFORMATION_ICON;
        config.pszMainInstruction = question;
        config.pszContent = details;
        config.cButtons = ARRAYSIZE(choices);
        config.pButtons = choices;
        config.nDefaultButton = IDCANCEL;
        config.pfCallback = Dialog::Notify;
        config.lpCallbackData = reinterpret_cast<LONG_PTR>(&dialog);
        const HRESULT status = TaskDialogIndirect(&config, nullptr, nullptr, nullptr);
        return FAILED(status) ? HRESULT_CODE(status) : dialog.result;
    }
}
#endif
