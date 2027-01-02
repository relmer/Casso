#pragma once

#include "Pch.h"
#include "Config/IFileSystem.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Win32FileSystem
//
//  Production IFileSystem implementation. All Win32 surface
//  (CreateFileW, FindFirstFileW, MoveFileExW, GetLastError) is
//  confined to Win32FileSystem.cpp. WriteAllText is implemented
//  via a "write temp, then MoveFileExW(MOVEFILE_REPLACE_EXISTING)"
//  pattern so any reader of `path` observes either the prior file
//  or the new file in full.
//
////////////////////////////////////////////////////////////////////////////////

class Win32FileSystem : public IFileSystem
{
public:
    Win32FileSystem() = default;

    HRESULT ReadAllText          (const std::wstring & path,
                                  std::string        & outContent) override;
    HRESULT WriteAllText         (const std::wstring & path,
                                  const std::string  & content) override;
    HRESULT AppendAllText        (const std::wstring & path,
                                  const std::string  & content) override;
    HRESULT RunLocked            (const std::wstring             & path,
                                  const std::function<HRESULT()> & work) override;
    bool    Exists               (const std::wstring & path) override;
    bool    DirectoryExists      (const std::wstring & path) override;
    HRESULT MakeDirectory        (const std::wstring & path) override;
    HRESULT Delete               (const std::wstring & path) override;
    HRESULT EnumerateFiles       (const std::wstring        & directory,
                                  std::vector<std::wstring> & outFilenames) override;
    HRESULT EnumerateDirectories (const std::wstring        & directory,
                                  std::vector<std::wstring> & outDirNames) override;
    HRESULT EnumerateEntries     (const std::wstring           & directory,
                                  std::vector<FileSystemEntry> & outEntries) override;
    HRESULT EnumerateAllEntries  (const std::wstring           & directory,
                                  std::vector<FileSystemEntry> & outEntries) override;
    HRESULT FindEntry            (const std::wstring & directory,
                                  const std::wstring & name,
                                  FileSystemEntry    & outEntry,
                                  bool               & outFound) override;
    HRESULT GetReadOnlyAttribute (const std::wstring & path,
                                  bool               & outReadOnly) override;
    HRESULT SetReadOnlyAttribute (const std::wstring & path,
                                  bool                 readOnly) override;
    HRESULT ResolveFinalPath     (const std::wstring & path,
                                  std::wstring       & outPath) override;

    //  Another Casso replacing a shared file blocks a read or a replace for
    //  a moment. Either is repeated until kBusyRetryMs has passed.
    static constexpr DWORD  kBusyRetryMs    = 1000;
    static constexpr DWORD  kBusyRetryStep  = 5;

    static bool  IsBusyError (DWORD error);

    //  Longer than a read and a replace that each wait kBusyRetryMs.
    static constexpr DWORD  kLockTimeoutMs  = 3000;

private:
    static std::wstring  GetLockName (const std::wstring & path);

    static HRESULT  ListEntries (const std::wstring           & directory,
                                 bool                           includeHidden,
                                 std::vector<FileSystemEntry> & outEntries);

    static FileSystemEntry  MakeEntry (const WIN32_FIND_DATAW & findData);
};
