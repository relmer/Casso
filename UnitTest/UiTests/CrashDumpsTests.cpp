#include "Pch.h"
#include "Gui/CrashDumps.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CrashDumpsTests
//
//  That Install registers a handler for each way the process can crash. The
//  handlers end the process, so none is called here. The test process's
//  handlers are put back afterward.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CrashDumpsTests)
{
public:

    using SignalFn = void (__cdecl *) (int);


    TEST_METHOD (InstallRegistersAHandlerForEveryKindOfCrash)
    {
        LPTOP_LEVEL_EXCEPTION_FILTER  filterWas    = SetUnhandledExceptionFilter (nullptr);
        std::terminate_handler        terminateWas = std::set_terminate (nullptr);
        SignalFn                      abortWas     = signal (SIGABRT, SIG_DFL);
        _invalid_parameter_handler    invalidWas   = _set_invalid_parameter_handler (nullptr);
        LPTOP_LEVEL_EXCEPTION_FILTER  filter       = nullptr;
        std::terminate_handler        terminate    = nullptr;
        SignalFn                      abort        = nullptr;
        _invalid_parameter_handler    invalid      = nullptr;



        CrashDumps::Install (std::filesystem::path(), nullptr);

        filter    = SetUnhandledExceptionFilter    (filterWas);
        terminate = std::set_terminate             (terminateWas);
        abort     = signal                         (SIGABRT, abortWas);
        invalid   = _set_invalid_parameter_handler (invalidWas);

        Assert::IsTrue (filter != nullptr,                      L"an unhandled exception");
        Assert::IsTrue (terminate != nullptr,                   L"std::terminate");
        Assert::IsTrue (abort != nullptr && abort != SIG_DFL,   L"abort");
        Assert::IsTrue (invalid != nullptr,                     L"an invalid C runtime argument");
    }
};
