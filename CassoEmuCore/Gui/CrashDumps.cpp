#include "Pch.h"

#include "Gui/CrashDumps.h"

#pragma comment(lib, "dbghelp.lib")





wchar_t                  CrashDumps::s_szFolder[MAX_PATH] = {};
CrashDumps::AfterDumpFn  CrashDumps::s_afterDump          = nullptr;
std::atomic<DWORD>       CrashDumps::s_crashThreadId      = 0;





////////////////////////////////////////////////////////////////////////////////
//
//  CrashDumps::Install
//
//  The folder is copied into a buffer here because the data folder choice
//  verifies a signature and allocates, neither of which is safe in a crash.
//
////////////////////////////////////////////////////////////////////////////////

void CrashDumps::Install (const std::filesystem::path & dataFolder, AfterDumpFn afterDump)
{
    HRESULT                hr         = S_OK;
    std::filesystem::path  folder;
    bool                   hasFolder  = !dataFolder.empty();
    bool                   fitsBuffer = false;
    errno_t                err        = 0;



    s_afterDump   = afterDump;
    s_szFolder[0] = L'\0';

    SetUnhandledExceptionFilter    (OnUnhandledException);
    std::set_terminate             (OnTerminate);
    signal                         (SIGABRT, OnAbort);
    _set_invalid_parameter_handler (OnInvalidParameter);

    CBR (hasFolder);

    folder     = dataFolder / L"CrashDumps";
    fitsBuffer = folder.native().size() < MAX_PATH;
    CBR (fitsBuffer);

    err = wcscpy_s (s_szFolder, MAX_PATH, folder.c_str());
    CBRA (err == 0);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrashDumps::OnUnhandledException
//
//  The exception then goes on to Windows Error Reporting, which ends the
//  process and logs it.
//
////////////////////////////////////////////////////////////////////////////////

LONG WINAPI CrashDumps::OnUnhandledException (EXCEPTION_POINTERS * info)
{
    HandleCrash (info);

    return EXCEPTION_CONTINUE_SEARCH;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrashDumps::OnTerminate
//
////////////////////////////////////////////////////////////////////////////////

void CrashDumps::OnTerminate()
{
    HandleCrashHere (static_cast<DWORD> (STATUS_FATAL_APP_EXIT));
    abort();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrashDumps::OnAbort
//
//  abort ends the process, through Windows Error Reporting, when this returns.
//  The C runtime removes the handler before each call, so it is registered
//  again first: otherwise a second thread's abort would end the process while
//  this one is writing.
//
////////////////////////////////////////////////////////////////////////////////

void __cdecl CrashDumps::OnAbort (int signalNumber)
{
    UNREFERENCED_PARAMETER (signalNumber);

    signal (SIGABRT, OnAbort);
    HandleCrashHere (static_cast<DWORD> (STATUS_FATAL_APP_EXIT));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrashDumps::OnInvalidParameter
//
//  If this returned, the C runtime function would return an error and the
//  program would run on. The process ends here instead, as it does with no
//  handler installed.
//
////////////////////////////////////////////////////////////////////////////////

void __cdecl CrashDumps::OnInvalidParameter (
    const wchar_t * expression,
    const wchar_t * function,
    const wchar_t * file,
    unsigned int    line,
    uintptr_t       reserved)
{
    UNREFERENCED_PARAMETER (expression);
    UNREFERENCED_PARAMETER (function);
    UNREFERENCED_PARAMETER (file);
    UNREFERENCED_PARAMETER (line);
    UNREFERENCED_PARAMETER (reserved);

    HandleCrashHere (static_cast<DWORD> (STATUS_INVALID_CRUNTIME_PARAMETER));
    __fastfail (FAST_FAIL_INVALID_ARG);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrashDumps::HandleCrashHere
//
//  For a crash with no exception: makes the exception record a debugger opens
//  the dump at, from where the thread is now.
//
////////////////////////////////////////////////////////////////////////////////

void CrashDumps::HandleCrashHere (DWORD code)
{
    CONTEXT             context = {};
    EXCEPTION_RECORD    record  = {};
    EXCEPTION_POINTERS  info    = { &record, &context };



    RtlCaptureContext (&context);

    record.ExceptionCode    = code;
    record.ExceptionFlags   = EXCEPTION_NONCONTINUABLE;
    record.ExceptionAddress = _ReturnAddress();

    HandleCrash (&info);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrashDumps::HandleCrash
//
//  Writes one dump per process. std::terminate is followed by abort, and a
//  handler can crash, so a second call on the crashing thread returns at once.
//  A second thread that crashes waits, since returning would end the process
//  while the first thread is writing.
//
////////////////////////////////////////////////////////////////////////////////

void CrashDumps::HandleCrash (EXCEPTION_POINTERS * info)
{
    DWORD  thisThread = GetCurrentThreadId();
    DWORD  noThread   = 0;
    bool   isFirst    = s_crashThreadId.compare_exchange_strong (noThread, thisThread);



    if (isFirst)
    {
        WriteDump (info);

        if (s_afterDump != nullptr)
        {
            s_afterDump();
        }
    }
    else if (s_crashThreadId.load() != thisThread)
    {
        Sleep (kOtherThreadWaitMs);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrashDumps::WriteDump
//
////////////////////////////////////////////////////////////////////////////////

void CrashDumps::WriteDump (EXCEPTION_POINTERS * info)
{
    wchar_t                         path[MAX_PATH]   = {};
    SYSTEMTIME                      now              = {};
    HANDLE                          file             = INVALID_HANDLE_VALUE;
    MINIDUMP_EXCEPTION_INFORMATION  exception        = { GetCurrentThreadId(), info, FALSE };



    if (s_szFolder[0] != L'\0')
    {
        (void) CreateDirectoryW (s_szFolder, nullptr);
        GetLocalTime (&now);

        if (swprintf_s (path, MAX_PATH, L"%s\\Casso-%04u%02u%02u-%02u%02u%02u.dmp", s_szFolder, now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond) > 0)
        {
            file = CreateFileW (path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        }
    }

    if (file != INVALID_HANDLE_VALUE)
    {
        (void) MiniDumpWriteDump (GetCurrentProcess(), GetCurrentProcessId(), file,
                                  static_cast<MINIDUMP_TYPE> (MiniDumpWithIndirectlyReferencedMemory | MiniDumpWithThreadInfo | MiniDumpWithUnloadedModules),
                                  &exception, nullptr, nullptr);
        CloseHandle (file);
    }
}
