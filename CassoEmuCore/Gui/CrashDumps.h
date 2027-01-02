#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CrashDumps
//
//  Writes a minidump to <data folder>\CrashDumps when the process crashes,
//  with the time in its file name, for debugging the crash afterward.
//
//  Four kinds of crash end the process, and each has a handler of its kind: an
//  unhandled exception on any thread, std::terminate, abort, and an invalid
//  argument to the C runtime. std::terminate on a thread other than the one
//  that called Install is dumped by the abort handler, because the C runtime has
//  a terminate handler per thread and the default one calls abort.
//
//  The handlers run on the crashing thread, where the heap may be damaged, so
//  they use only the stack and buffers filled in by Install.
//
////////////////////////////////////////////////////////////////////////////////

class CrashDumps
{
public:
    using AfterDumpFn = void (*)();

    // `afterDump`, which may be null, is called once the dump is written.
    // With an empty data folder, or one whose path doesn't fit the buffer, no
    // dump is written.
    static void  Install (const std::filesystem::path & dataFolder, AfterDumpFn afterDump);

private:
    static LONG WINAPI   OnUnhandledException (EXCEPTION_POINTERS * info);
    static void          OnTerminate          ();
    static void __cdecl  OnAbort              (int signalNumber);
    static void __cdecl  OnInvalidParameter   (const wchar_t * expression, const wchar_t * function, const wchar_t * file, unsigned int line, uintptr_t reserved);

    static void  HandleCrash       (EXCEPTION_POINTERS * info);
    static void  HandleCrashHere   (DWORD code);
    static void  WriteDump         (EXCEPTION_POINTERS * info);

    // How long a second crashing thread waits for the first one's dump.
    static constexpr DWORD  kOtherThreadWaitMs = 30000;

    static wchar_t               s_szFolder[MAX_PATH];
    static AfterDumpFn           s_afterDump;
    static std::atomic<DWORD>    s_crashThreadId;
};
