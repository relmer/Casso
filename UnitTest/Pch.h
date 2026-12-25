#pragma once



// CassoEmuCore/Pch.h must come first: it includes <windows.h> before
// Ehm.h, so Ehm.h binds to the real winerror.h HRESULT codes instead
// of its portable-path fallbacks (which winerror.h would then
// redefine, spraying C4005 through every PCH rebuild).
#include "../CassoEmuCore/Pch.h"
#include "../CassoCore/Pch.h"
#include "Pch.h"

// winnt.h #defines these as intrinsic aliases (_bittest etc.) which
// mangles unrelated test calls like CpuOperations::BitTest into
// CpuOperations::_bittest at link time. We don't use the intrinsics
// from test code, so undefine them right here in the test Pch.
#undef BitTest
#undef BitTestAndSet
#undef BitTestAndReset
#undef BitTestAndComplement

#include <cstdlib>
#include <cstring>
#include <exception>
#include <future>
#include <regex>

#include <CppUnitTest.h>

//  A DLL has at most 65,535 exports. The framework's TEST_METHOD exports a
//  function for each test and, because the function is exported, both of its
//  static locals. This is the same macro with s_Info in a function that isn't
//  exported, so each test takes two exports rather than three. The framework
//  finds a test by its s_Metadata, through the testdata$ section, and its
//  function, which are the same as in the framework's macro.
#undef TEST_METHOD
#define TEST_METHOD(methodName)\
    static const ::Microsoft::VisualStudio::CppUnitTestFramework::MemberMethodInfo * CALLING_CONVENTION CATNAME (MakeTestMethodInfo_, methodName) (const ::Microsoft::VisualStudio::CppUnitTestFramework::MethodMetadata * metadata)\
    {\
        static ::Microsoft::VisualStudio::CppUnitTestFramework::MemberMethodInfo  s_Info = { ::Microsoft::VisualStudio::CppUnitTestFramework::MemberMethodInfo::TestMethod, { NULL }, metadata };\
        s_Info.method.pVoidMethod = static_cast<::Microsoft::VisualStudio::CppUnitTestFramework::TestClassImpl::__voidFunc> (&ThisClass::methodName);\
        return &s_Info;\
    }\
    static const EXPORT_METHOD ::Microsoft::VisualStudio::CppUnitTestFramework::MemberMethodInfo * CALLING_CONVENTION CATNAME (__GetTestMethodInfo_, methodName)()\
    {\
        __GetTestClassInfo();\
        __GetTestVersion();\
        ALLOCATE_TESTDATA_SECTION_METHOD\
        static const ::Microsoft::VisualStudio::CppUnitTestFramework::MethodMetadata s_Metadata = { L"TestMethodInfo", L## #methodName, reinterpret_cast<const unsigned char *> (__FUNCTION__), reinterpret_cast<const unsigned char *> (__FUNCDNAME__), __WFILE__, __LINE__ };\
        return CATNAME (MakeTestMethodInfo_, methodName) (&s_Metadata);\
    }\
    void methodName()

// The AddressSanitizer flavor (CassoSanitize=Address) checks for a report
// and for poisoned memory through the sanitizer's own interface.
#ifdef __SANITIZE_ADDRESS__
#include <sanitizer/asan_interface.h>
#endif

#include "HResultAssert.h"

//  Master's tests take these through headers that now declare them only.
#include "Core/JsonValue.h"
#include "Devices/Disk/MountDiagnosis.h"
#include "Devices/Printer/RgbaImage.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "Machines/MachineDefinition.h"

//  Slow to compile, and rarely changes.
#include "UiTests/InMemoryFileSystem.h"
