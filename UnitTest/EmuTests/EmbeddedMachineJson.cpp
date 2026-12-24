#include "Pch.h"

#include "EmbeddedMachineJson.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

namespace fs = std::filesystem;

//  The module this code is linked into, the test assembly. See DemoAssets.cpp.
extern "C" IMAGE_DOS_HEADER  __ImageBase;





////////////////////////////////////////////////////////////////////////////////
//
//  EmbeddedMachineJson::Load
//
////////////////////////////////////////////////////////////////////////////////

std::string EmbeddedMachineJson::Load (int resourceId)
{
    HMODULE       module = reinterpret_cast<HMODULE> (&__ImageBase);
    HRSRC         found  = FindResourceW (module, MAKEINTRESOURCEW (resourceId), RT_RCDATA);
    HGLOBAL       loaded = nullptr;
    DWORD         size   = 0;
    const void *  data   = nullptr;



    Assert::IsNotNull (found, L"a machine configuration is missing from the test assembly; MachineConfigs.rc did not compile it in");

    size   = SizeofResource (module, found);
    loaded = LoadResource (module, found);
    data   = (loaded != nullptr) ? LockResource (loaded) : nullptr;

    Assert::IsTrue (size > 0 && data != nullptr, L"a machine configuration is embedded but empty");

    return (data != nullptr) ? std::string (static_cast<const char *> (data), size) : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmbeddedMachineJson::LoadFromCassoExe
//
////////////////////////////////////////////////////////////////////////////////

std::string EmbeddedMachineJson::LoadFromCassoExe (int resourceId)
{
    constexpr DWORD  kFlags  = LOAD_LIBRARY_AS_IMAGE_RESOURCE | LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE;
    fs::path         exePath = LocateCassoExe();
    HMODULE          module  = nullptr;
    HRSRC            found   = nullptr;
    HGLOBAL          loaded  = nullptr;
    const void     * data    = nullptr;
    DWORD            size    = 0;
    std::string      bytes;



    Assert::IsFalse (exePath.empty(), L"Casso.exe isn't beside the test assembly");

    module = LoadLibraryExW (exePath.c_str(), nullptr, kFlags);
    Assert::IsNotNull (module, L"Casso.exe can't be loaded");

    found  = FindResourceW (module, MAKEINTRESOURCEW (resourceId), RT_RCDATA);
    size   = (found  != nullptr) ? SizeofResource (module, found) : 0;
    loaded = (found  != nullptr) ? LoadResource   (module, found) : nullptr;
    data   = (loaded != nullptr) ? LockResource   (loaded)        : nullptr;

    if (data != nullptr)
    {
        bytes.assign (static_cast<const char *> (data), size);
    }

    FreeLibrary (module);

    Assert::IsFalse (bytes.empty(), L"the resource is missing from Casso.exe or is empty");

    return bytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmbeddedMachineJson::LocateCassoExe
//
////////////////////////////////////////////////////////////////////////////////

fs::path EmbeddedMachineJson::LocateCassoExe()
{
    wchar_t   buf[MAX_PATH] = {};
    HMODULE   hSelf         = nullptr;
    BOOL      ok            = FALSE;
    fs::path  candidate;
    fs::path  found;



    ok = GetModuleHandleExW (
        GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
        GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR> (&EmbeddedMachineJson::LocateCassoExe),
        &hSelf);

    // Locate this DLL by an address inside it, then look for Casso.exe as a
    // sibling -- vstest drops both binaries in the same output folder. Any
    // step failing means "not found", which the caller reports.
    if (ok && hSelf != nullptr && GetModuleFileNameW (hSelf, buf, MAX_PATH) != 0)
    {
        candidate = fs::path (buf).parent_path() / L"Casso.exe";

        if (fs::exists (candidate))
        {
            found = candidate;
        }
    }

    return (found);
}
