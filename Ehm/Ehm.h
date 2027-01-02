#pragma once





//
// EHM — Error Handling Macros
//
// Portable version: uses standard C++ by default.
// If <windows.h> has been included (via Pch.h), uses native Windows APIs.
//





#define ErrorLabel          Error

#define __EHM_ASSERT        true
#define __EHM_NO_ASSERT     false





//
// Platform detection — _WINDOWS_ is defined by <windows.h> after inclusion
//

#ifdef _WINDOWS_
    // Windows path — full Win32 support
#else
    // Portable C++ path — define HRESULT and friends if not already present

    #ifndef _HRESULT_DEFINED
        #define _HRESULT_DEFINED
        typedef long HRESULT;
    #endif

    #ifndef S_OK
        #define S_OK              ((HRESULT) 0L)
    #endif
    #ifndef S_FALSE
        #define S_FALSE           ((HRESULT) 1L)
    #endif
    #ifndef E_FAIL
        #define E_FAIL            ((HRESULT) 0x80004005L)
    #endif
    #ifndef E_OUTOFMEMORY
        #define E_OUTOFMEMORY     ((HRESULT) 0x8007000EL)
    #endif
    #ifndef E_INVALIDARG
        #define E_INVALIDARG      ((HRESULT) 0x80070057L)
    #endif
    #ifndef E_UNEXPECTED
        #define E_UNEXPECTED      ((HRESULT) 0x8000FFFFL)
    #endif

    #ifndef SUCCEEDED
        #define SUCCEEDED(hr)     (((HRESULT)(hr)) >= 0)
    #endif
    #ifndef FAILED
        #define FAILED(hr)        (((HRESULT)(hr)) < 0)
    #endif

#endif



//
// Character set detection — UNICODE is set by project CharacterSet=Unicode
//

#if defined(UNICODE) && defined(_WINDOWS_)
    #define WIDEN2(x)       L ## x
    #define WIDEN(x)        WIDEN2(x)
    #define __WFUNCTION__   WIDEN(__FUNCTION__)
    #define __WFILE__       WIDEN(__FILE__)

    void DEBUGMSG   (LPCWSTR pszFormat, ...);
    void RELEASEMSG (LPCWSTR pszFormat, ...);
#elif defined(UNICODE)
    #define WIDEN2(x)       L ## x
    #define WIDEN(x)        WIDEN2(x)
    #define __WFUNCTION__   WIDEN(__FUNCTION__)
    #define __WFILE__       WIDEN(__FILE__)

    void DEBUGMSG   (const wchar_t * pszFormat, ...);
    void RELEASEMSG (const wchar_t * pszFormat, ...);
#else
    void DEBUGMSG   (const char * pszFormat, ...);
    void RELEASEMSG (const char * pszFormat, ...);
#endif



//
// Breakpoint hook -- called when an EHM assertion (the *A macro
// variants, or a bare ASSERT) fails in a debug build. The handler is
// handed the fully-formatted "file(line) - func - Assertion failed:
// expr" text so a GUI host can surface it (e.g. a MessageBox) instead
// of the raw int 3 that otherwise becomes a silent WER crash when no
// debugger is attached. With no handler installed, EhmBreakpoint falls
// back to __debugbreak().
//

#ifdef UNICODE
    typedef void (*EHM_BREAKPOINT_FUNC)(const wchar_t * message);
#else
    typedef void (*EHM_BREAKPOINT_FUNC)(const char * message);
#endif

extern EHM_BREAKPOINT_FUNC g_pfnBreakpoint;

void SetBreakpointFunction (EHM_BREAKPOINT_FUNC func);

#ifdef UNICODE
    void EhmBreakpoint (const wchar_t * file, int line, const wchar_t * func, const wchar_t * expr);
#else
    void EhmBreakpoint (const char * file, int line, const char * func, const char * expr);
#endif



#if defined(DBG) || defined(DEBUG) || defined(_DEBUG)
    #define EHM_BREAKPOINT(__file, __line, __func, __expr) \
        EhmBreakpoint ((__file), (__line), (__func), (__expr))
#else
    #define EHM_BREAKPOINT(__file, __line, __func, __expr)  ((void) 0)
#endif



#ifdef UNICODE
    #define ASSERT(__condition)                                                 \
        if (!(__condition))                                                     \
        {                                                                       \
            EHM_BREAKPOINT (__WFILE__, __LINE__, __WFUNCTION__, L#__condition);  \
        }
#else
    #define ASSERT(__condition)                                                 \
        if (!(__condition))                                                     \
        {                                                                       \
            EHM_BREAKPOINT (__FILE__, __LINE__, __FUNCTION__, #__condition);     \
        }
#endif



//
// Core base implementation — all EHM macros route through this
//
// fFailed:    condition already evaluated to true = failure
// fAssert:    if true, ASSERT on failure (debug builds only)
// hrDefault:  HRESULT to set if fReplaceHr is false
// fReplaceHr: if true, use hrReplace instead of hrDefault
// hrReplace:  replacement HRESULT (only used when fReplaceHr is true)
// onFailure:  expression to execute on failure (e.g., set error string)
//

#define __EHM_NO_ACTION     ((void) 0)

#define __EHM_Base(__fFailed, __fAssert, __hrDefault, __fReplaceHr, __hrReplace, __onFailure) \
{                                                                                           \
    if (__fFailed)                                                                          \
    {                                                                                       \
        if (__fAssert)                                                                      \
        {                                                                                   \
            ASSERT (false);                                                                 \
        }                                                                                   \
                                                                                            \
        __onFailure;                                                                        \
        hr = (__fReplaceHr) ? (__hrReplace) : (__hrDefault);                                \
        goto ErrorLabel;                                                                    \
    }                                                                                       \
}



//
// Family wrappers — each computes its condition and default hr,
// then delegates to __EHM_Base
//

// A removed or reset graphics device. The driver was updated or restarted, or
// the adapter changed, so the failure is not a defect and the CHR family does
// not assert on it. The caller gets the failed HRESULT.
constexpr bool EhmIsDeviceLost (HRESULT hr)
{
    return hr == (HRESULT) 0x887A0005L      // DXGI_ERROR_DEVICE_REMOVED
        || hr == (HRESULT) 0x887A0006L      // DXGI_ERROR_DEVICE_HUNG
        || hr == (HRESULT) 0x887A0007L      // DXGI_ERROR_DEVICE_RESET
        || hr == (HRESULT) 0x887A0020L      // DXGI_ERROR_DRIVER_INTERNAL_ERROR
        || hr == (HRESULT) 0x8899000CL;     // D2DERR_RECREATE_TARGET
}

// CHR — check HRESULT.  Captures hrTest in a temp to avoid
// double evaluation and to preserve the original HRESULT.
#define __CHR(__hrTest, __fAssert, __fReplaceHr, __hrReplace, __onFailure)                  \
{                                                                                           \
    HRESULT __hr = (__hrTest);                                                              \
    __EHM_Base (FAILED (__hr), (__fAssert) && !EhmIsDeviceLost (__hr), __hr,                \
                __fReplaceHr, __hrReplace, __onFailure)                                     \
}

// CBR — check bool.  Default hr is E_FAIL.
#define __CBR(__brTest, __fAssert, __fReplaceHr, __hrReplace, __onFailure)                  \
    __EHM_Base (!(__brTest), __fAssert, E_FAIL, __fReplaceHr, __hrReplace, __onFailure)

// CWR — check Win32 BOOL.  Captures GetLastError() immediately
// before onFailure can overwrite it.
#ifdef _WINDOWS_
    #define __CWR_DEFAULT_HR    HRESULT_FROM_WIN32 (::GetLastError())
#else
    #define __CWR_DEFAULT_HR    E_FAIL
#endif

#define __CWR(__fSuccess, __fAssert, __fReplaceHr, __hrReplace, __onFailure)                \
{                                                                                           \
    if (!(__fSuccess))                                                                      \
    {                                                                                       \
        HRESULT __cwrHr = __CWR_DEFAULT_HR;                                                 \
        __EHM_Base (true, __fAssert, __cwrHr, __fReplaceHr, __hrReplace, __onFailure)       \
    }                                                                                       \
}

// CPR — check pointer for null.  Default hr is E_OUTOFMEMORY.
#define __CPR(__prTest, __fAssert, __fReplaceHr, __hrReplace, __onFailure)                  \
    __EHM_Base ((__prTest) == nullptr, __fAssert, E_OUTOFMEMORY, __fReplaceHr, __hrReplace, __onFailure)



//
// IGNORE_RETURN_VALUE
//
// Overwrites an already-captured result with a neutral reset value, making
// the discard explicit. The reset value must be a COMPILE-TIME CONSTANT --
// S_OK, false, 0, an enumerator, a constexpr named constant. The constexpr
// local below is what enforces that: a runtime expression as the second
// argument -- above all a function call, which would make this an
// assignment dressed up as an ignore -- fails to compile at the use site
// (C2131). Capture first, then neutralize:
//
//     hr = Foo (...);
//     IGNORE_RETURN_VALUE (hr, S_OK);
//

#define IGNORE_RETURN_VALUE(__result, __new_value)                                          \
{                                                                                           \
    constexpr auto __ehmResetValue = (__new_value);                                         \
    __result = __ehmResetValue;                                                             \
}



//
// CHR variants — check HRESULT
//
// Suffix key:  A = assert, Ex = replace hr, F = failure action, N = notify user
// Suffixes compose, e.g. FEx = run failure action AND replace hr.
//

#define CHR(__hrTest)                               __CHR (__hrTest, __EHM_NO_ASSERT, false, 0, __EHM_NO_ACTION)
#define CHRA(__hrTest)                              __CHR (__hrTest, __EHM_ASSERT,    false, 0, __EHM_NO_ACTION)
#define CHREx(__hrTest, __hrReplace)                __CHR (__hrTest, __EHM_NO_ASSERT, true,  __hrReplace, __EHM_NO_ACTION)
#define CHRAEx(__hrTest, __hrReplace)               __CHR (__hrTest, __EHM_ASSERT,    true,  __hrReplace, __EHM_NO_ACTION)
#define CHRF(__hrTest, __onFailure)                 __CHR (__hrTest, __EHM_NO_ASSERT, false, 0, __onFailure)
#define CHRAF(__hrTest, __onFailure)                __CHR (__hrTest, __EHM_ASSERT,    false, 0, __onFailure)
#define CHRFEx(__hrTest, __hrReplace, __onFailure)  __CHR (__hrTest, __EHM_NO_ASSERT, true, __hrReplace, __onFailure)
#define CHRAFEx(__hrTest, __hrReplace, __onFailure) __CHR (__hrTest, __EHM_ASSERT,    true, __hrReplace, __onFailure)
#define CHRN(__hrTest, __msg)                       __CHR (__hrTest, __EHM_NO_ASSERT, false, 0, EhmNotifyUser (__msg))



//
// CWR variants — check Win32 BOOL (SetLastError-based)
//

#define CWR(__fSuccess)                               __CWR (__fSuccess, __EHM_NO_ASSERT, false, 0, __EHM_NO_ACTION)
#define CWRA(__fSuccess)                              __CWR (__fSuccess, __EHM_ASSERT,    false, 0, __EHM_NO_ACTION)
#define CWREx(__fSuccess, __hrReplace)                __CWR (__fSuccess, __EHM_NO_ASSERT, true,  __hrReplace, __EHM_NO_ACTION)
#define CWRAEx(__fSuccess, __hrReplace)               __CWR (__fSuccess, __EHM_ASSERT,    true,  __hrReplace, __EHM_NO_ACTION)
#define CWRF(__fSuccess, __onFailure)                 __CWR (__fSuccess, __EHM_NO_ASSERT, false, 0, __onFailure)
#define CWRAF(__fSuccess, __onFailure)                __CWR (__fSuccess, __EHM_ASSERT,    false, 0, __onFailure)
#define CWRFEx(__fSuccess, __hrReplace, __onFailure)  __CWR (__fSuccess, __EHM_NO_ASSERT, true, __hrReplace, __onFailure)
#define CWRAFEx(__fSuccess, __hrReplace, __onFailure) __CWR (__fSuccess, __EHM_ASSERT,    true, __hrReplace, __onFailure)



//
// CBR variants — check bool condition
//
// Pass a SUCCESS condition: bail when __brTest is false. Use these for
// error conditions — CBREx/CBRAEx supply a specific failure HRESULT.
//

#define CBR(__brTest)                               __CBR (__brTest, __EHM_NO_ASSERT, false, 0, __EHM_NO_ACTION)
#define CBRA(__brTest)                              __CBR (__brTest, __EHM_ASSERT,    false, 0, __EHM_NO_ACTION)
#define CBREx(__brTest, __hrReplace)                __CBR (__brTest, __EHM_NO_ASSERT, true,  __hrReplace, __EHM_NO_ACTION)
#define CBRAEx(__brTest, __hrReplace)               __CBR (__brTest, __EHM_ASSERT,    true,  __hrReplace, __EHM_NO_ACTION)
#define CBRF(__brTest, __onFailure)                 __CBR (__brTest, __EHM_NO_ASSERT, false, 0, __onFailure)
#define CBRAF(__brTest, __onFailure)                __CBR (__brTest, __EHM_ASSERT,    false, 0, __onFailure)
#define CBRFEx(__brTest, __hrReplace, __onFailure)  __CBR (__brTest, __EHM_NO_ASSERT, true, __hrReplace, __onFailure)
#define CBRAFEx(__brTest, __hrReplace, __onFailure) __CBR (__brTest, __EHM_ASSERT,    true, __hrReplace, __onFailure)
#define CBRN(__brTest, __msg)                       __CBR (__brTest, __EHM_NO_ASSERT, false, 0, EhmNotifyUser (__msg))

// BAIL_OUT_IF — early-out guard, NOT an error check. Pass a TRUE-to-exit
// condition (opposite polarity to CBR). Reserve this for legitimate
// non-error early returns; for genuine error conditions use CBREx instead.
#define BAIL_OUT_IF(__boolTest, __hrReplace) \
    __CBR (!(__boolTest), __EHM_NO_ASSERT, true, __hrReplace, __EHM_NO_ACTION)



//
// CPR variants — check pointer for null
//

// There are deliberately NO -Ex variants here. CPR tests an allocation
// result, and an allocation failure is always E_OUTOFMEMORY -- there is no
// other honest code to substitute. Wanting a different HRESULT means the
// check is not an allocation check at all, so it belongs on another family:
//
//   parameter validation ............ CBRAEx (ptr, E_INVALIDARG)
//   member-state precondition ....... CBRA   (m_foo)
//   Win32 API returning a pointer ... CWRA   (ptr)   -- keeps GetLastError
//
// Leaving CPREx defined only invited that mistake: both of its uses guarded
// GlobalLock, a Win32 call, and flattened its real error to E_FAIL.
#define CPR(__prTest)                               __CPR (__prTest, __EHM_NO_ASSERT, false, 0, __EHM_NO_ACTION)
#define CPRA(__prTest)                              __CPR (__prTest, __EHM_ASSERT,    false, 0, __EHM_NO_ACTION)
#define CPRF(__prTest, __onFailure)                 __CPR (__prTest, __EHM_NO_ASSERT, false, 0, __onFailure)
#define CPRAF(__prTest, __onFailure)                __CPR (__prTest, __EHM_ASSERT,    false, 0, __onFailure)



//
// User notification — auto-detects GUI vs console at runtime
//

#ifdef UNICODE
    typedef void (*EHM_NOTIFY_FUNC)(const wchar_t * message);
#else
    typedef void (*EHM_NOTIFY_FUNC)(const char * message);
#endif

extern EHM_NOTIFY_FUNC g_pfnNotify;

void SetNotifyFunction (EHM_NOTIFY_FUNC func);

#ifdef UNICODE
    void EhmNotifyUser (const wchar_t * message);
#else
    void EhmNotifyUser (const char * message);
#endif





