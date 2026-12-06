#include "Pch.h"
#include "EmuTests/EmbeddedMachineJson.h"
#include "Core/PathResolver.h"
#include "resource.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace fs = std::filesystem;





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerOpenScenarioTests
//
//  The built Casso, started minimized in a data folder of the test's with
//  the checkout's ROMs, machines, themes and drive sounds, and with a machine
//  and boot disk given, so no download or disk picker is offered, opens its
//  debugger window for the Debug menu's Debugger command. A menu command whose handler case is lost passes every unit
//  test, as one lost in a merge did.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DebuggerOpenScenarioTests)
{
public:

    static constexpr DWORD           kStartMs = 20'000;
    static constexpr DWORD           kOpenMs  = 10'000;
    static constexpr DWORD           kPollMs  = 50;
    static constexpr const wchar_t * kTitle   = L"ScenarioTest debugger open";


    struct Found
    {
        DWORD            processId = 0;
        const wchar_t  * className = nullptr;
        const wchar_t  * title     = nullptr;
        HWND             hwnd      = nullptr;
    };


    //  A visible top-level window of the process, of the class, or whose
    //  title contains the text.
    static HWND FindWindowOf (DWORD processId, const wchar_t * className, const wchar_t * title)
    {
        Found  found { processId, className, title };



        EnumWindows ([] (HWND hwnd, LPARAM param) -> BOOL
        {
            Found    & search    = *(Found *) param;
            DWORD      pid       = 0;
            wchar_t    text[256] = {};



            GetWindowThreadProcessId (hwnd, &pid);

            if (pid != search.processId)
            {
                return TRUE;
            }

            if (search.className != nullptr)
            {
                GetClassNameW (hwnd, text, (int) std::size (text));
            }
            else
            {
                GetWindowTextW (hwnd, text, (int) std::size (text));
            }

            if ((search.className != nullptr && wcscmp (text, search.className) == 0) ||
                (search.title     != nullptr && wcsstr (text, search.title)     != nullptr))
            {
                search.hwnd = hwnd;
                return FALSE;
            }

            return TRUE;
        }, (LPARAM) &found);

        return found.hwnd;
    }


    static HWND WaitForWindow (DWORD processId, const wchar_t * className, const wchar_t * title, DWORD timeoutMs)
    {
        ULONGLONG  end  = GetTickCount64() + timeoutMs;
        HWND       hwnd = nullptr;



        while (hwnd == nullptr && GetTickCount64() < end)
        {
            hwnd = FindWindowOf (processId, className, title);

            if (hwnd == nullptr)
            {
                Sleep (kPollMs);
            }
        }

        return hwnd;
    }


    TEST_METHOD (TheDebuggerCommandOpensTheDebugger)
    {
        fs::path             exe     = EmbeddedMachineJson::LocateCassoExe();
        fs::path             data    = PathResolver::GetDataFolder();
        fs::path             profile = fs::temp_directory_path() / std::format (L"CassoDebuggerOpen-{}", GetCurrentProcessId());
        fs::path             disk    = profile / L"boot.dsk";
        std::wstring         command = std::format (L"\"{}\" --machine Apple2eEnhanced --disk1 \"{}\" --title \"{}\"", exe.wstring(), disk.wstring(), kTitle);
        STARTUPINFOW         startup = { sizeof (startup) };
        PROCESS_INFORMATION  process = {};
        HWND                 main    = nullptr;
        HWND                 opened  = nullptr;
        BOOL                 started = FALSE;



        fs::remove_all    (profile);
        fs::create_directories (profile);

        for (const wchar_t * folder : { L"Devices", L"Machines", L"Themes", L"Drive Sounds" })
        {
            fs::copy (data / folder, profile / folder, fs::copy_options::recursive);
        }

        fs::copy_file (data / L"Disks" / L"DOS 3.3 System Master.dsk", disk);

        startup.dwFlags     = STARTF_USESHOWWINDOW;
        startup.wShowWindow = SW_SHOWMINNOACTIVE;

        SetEnvironmentVariableW (L"CASSO_PROFILE_DIR", profile.c_str());
        started = CreateProcessW (nullptr, command.data(), nullptr, nullptr, FALSE, 0, nullptr, exe.parent_path().c_str(), &startup, &process);
        SetEnvironmentVariableW (L"CASSO_PROFILE_DIR", nullptr);

        Assert::IsTrue (started != FALSE, L"Casso starts");

        main = WaitForWindow (process.dwProcessId, nullptr, kTitle, kStartMs);

        if (main != nullptr)
        {
            PostMessageW (main, WM_COMMAND, IDM_VIEW_DEBUGGER, 0);
            opened = WaitForWindow (process.dwProcessId, L"CassoDebuggerWindow", nullptr, kOpenMs);
        }

        TerminateProcess (process.hProcess, 0);
        WaitForSingleObject (process.hProcess, kOpenMs);
        CloseHandle (process.hProcess);
        CloseHandle (process.hThread);

        std::error_code  ignored;
        fs::remove_all (profile, ignored);

        Assert::IsNotNull (main,   L"the machine's window opens");
        Assert::IsNotNull (opened, L"the Debugger command opens the debugger");
    }
};
