#include "Pch.h"
#include "EmuTests/EmbeddedMachineJson.h"
#include "GuestSession.h"
#include "Core/PathResolver.h"
#include "resource.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace fs = std::filesystem;





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerOpenScenarioTests
//
//  The built Casso, started minimized in a data folder of the test's with
//  the checkout's ROMs, and with a machine and boot disk given, opens its
//  debugger window for the Debug menu's Debugger command. A menu command whose
//  handler case is lost passes every unit test, as one lost in a merge did.
//
//  Casso writes its machine configs, themes and drive sounds to a new data
//  folder when it starts. The Disk II sounds are a download, so the test's
//  preferences decline it, and no dialog opens before the machine's window.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DebuggerOpenScenarioTests)
{
public:

    static constexpr DWORD           kStartMs = 20'000;
    static constexpr DWORD           kOpenMs  = 10'000;
    static constexpr DWORD           kPollMs  = 50;
    static constexpr const wchar_t * kTitle   = L"ScenarioTest debugger open";
    static constexpr const char    * kPrefs   = "{ \"audioDownloadConsent\": \"decline\" }";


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


    //  The process's exit code, and each of its windows with a title and the
    //  text in it, for a failure's message.
    static std::wstring DescribeProcess (HANDLE process, DWORD processId)
    {
        struct Search
        {
            DWORD         processId = 0;
            std::wstring  text;
        };

        Search  search   { processId };
        DWORD   exitCode = 0;



        GetExitCodeProcess (process, &exitCode);

        search.text = exitCode == STILL_ACTIVE ? std::wstring (L"Casso is running.") : std::format (L"Casso exited with {}.", exitCode);

        EnumWindows ([] (HWND hwnd, LPARAM param) -> BOOL
        {
            Search   & found     = *(Search *) param;
            DWORD      pid       = 0;
            wchar_t    text[512] = {};



            GetWindowThreadProcessId (hwnd, &pid);

            if (pid == found.processId && GetWindowTextW (hwnd, text, (int) std::size (text)) > 0)
            {
                found.text += std::format (L" Window: {}.", text);

                EnumChildWindows (hwnd, [] (HWND child, LPARAM childParam) -> BOOL
                {
                    wchar_t  childText[512] = {};



                    if (GetWindowTextW (child, childText, (int) std::size (childText)) > 0)
                    {
                        ((Search *) childParam)->text += std::format (L" [{}]", childText);
                    }

                    return TRUE;
                }, param);
            }

            return TRUE;
        }, (LPARAM) &search);

        return search.text;
    }


    static void WriteFile (const fs::path & path, const char * data, size_t size)
    {
        std::ofstream  file (path, std::ios::binary);



        file.write (data, (std::streamsize) size);
        file.close();

        Assert::IsFalse (file.fail(), path.c_str());
    }


    TEST_METHOD (TheDebuggerCommandOpensTheDebugger)
    {
        std::vector<Byte>    master  = GuestSession::RequireDos33Master();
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
        std::wstring         state;



        fs::remove_all    (profile);
        fs::create_directories (profile);

        for (const wchar_t * folder : { L"Devices", L"Machines" })
        {
            fs::copy (data / folder, profile / folder, fs::copy_options::recursive);
        }

        WriteFile (disk,                        (const char *) master.data(), master.size());
        WriteFile (profile / L"UserPrefs.json", kPrefs,                       strlen (kPrefs));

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

        state = DescribeProcess (process.hProcess, process.dwProcessId);

        TerminateProcess (process.hProcess, 0);
        WaitForSingleObject (process.hProcess, kOpenMs);
        CloseHandle (process.hProcess);
        CloseHandle (process.hThread);

        std::error_code  ignored;
        fs::remove_all (profile, ignored);

        Assert::IsNotNull (main,   (L"the machine's window opens. " + state).c_str());
        Assert::IsNotNull (opened, (L"the Debugger command opens the debugger. " + state).c_str());
    }
};
