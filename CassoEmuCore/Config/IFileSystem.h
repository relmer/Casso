#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IFileSystem
//
//  Test-friendly abstraction over the small subset of file-system
//  operations Casso needs for its JSON config / preferences plumbing.
//  Overhaul : the interface speaks only in
//  std::wstring paths and primitive byte payloads. Win32 types
//  (HANDLE, DWORD, GetLastError state) MUST NOT appear on the
//  interface surface — the production implementation hides them in
//  Win32FileSystem.cpp; unit tests substitute InMemoryFileSystem
//  (UnitTest/UiTests/InMemoryFileSystem.h, introduced in ).
//
//  All operations follow Casso's EHM pattern: HRESULT return, no
//  thrown exceptions. WriteAllText is atomic on success — the
//  production implementation writes to a sibling temp file and
//  performs MoveFileExW with MOVEFILE_REPLACE_EXISTING so partial
//  writes can never leave a corrupt config in place. EnumerateFiles
//  is non-recursive and reports only files (not subdirectories);
//  the caller filters by extension as needed.
//
////////////////////////////////////////////////////////////////////////////////

//
//  One entry from EnumerateEntries: a file or sub-directory of the listed
//  folder, with the metadata the file-browse UI sorts and displays.
//  modifiedUnix is seconds since the Unix epoch (UTC).
//
struct FileSystemEntry
{
    std::wstring  name;
    bool          isFolder     = false;
    uint64_t      sizeBytes    = 0;
    int64_t       modifiedUnix = 0;

    //  Set only by EnumerateAllEntries; EnumerateEntries lists no hidden or
    //  system entries to begin with.
    bool          isHidden     = false;
    bool          isSystem     = false;
    bool          isCompressed = false;
    bool          isEncrypted  = false;

    //  A folder marked read-only or system may have a desktop.ini with a
    //  name to show in place of its own, as Explorer shows "Camera Roll".
    bool          isReadOnly   = false;
};



class IFileSystem
{
public:
    virtual ~IFileSystem() = default;

    // Reads the entire file as raw bytes.
    virtual HRESULT ReadAllText          (const std::wstring & path,
                                          std::string        & outContent) = 0;

    // Atomically replaces `path` with `content`.
    virtual HRESULT WriteAllText         (const std::wstring & path,
                                          const std::string  & content) = 0;

    // Adds `content` to the end of `path`, creating it when it is not there.
    virtual HRESULT AppendAllText        (const std::wstring & path,
                                          const std::string  & content) = 0;

    // Runs `work`, which reads `path` and writes it back, while no other
    // RunLocked on the same path runs in any process. Returns the result of
    // `work`, or a failure without running it. When only one process uses the
    // file system, a lock isn't needed, so the default only runs `work`.
    virtual HRESULT RunLocked            (const std::wstring             & path,
                                          const std::function<HRESULT()> & work)
    {
        UNREFERENCED_PARAMETER (path);

        return work();
    }

    // True iff `path` exists and is a regular file.
    virtual bool    Exists               (const std::wstring & path) = 0;

    // True iff `path` exists and is a directory.
    virtual bool    DirectoryExists      (const std::wstring & path) = 0;

    // Creates the directory `path`, whose parent exists. S_OK when it is
    // there already.
    virtual HRESULT MakeDirectory        (const std::wstring & path) = 0;

    // Deletes `path` if it exists.
    virtual HRESULT Delete               (const std::wstring & path) = 0;

    // Non-recursive listing of bare filenames.
    virtual HRESULT EnumerateFiles       (const std::wstring        & directory,
                                          std::vector<std::wstring> & outFilenames) = 0;

    // Non-recursive listing of bare sub-directory names.
    virtual HRESULT EnumerateDirectories (const std::wstring        & directory,
                                          std::vector<std::wstring> & outDirNames) = 0;

    // Non-recursive listing of files AND sub-directories with metadata.
    // Hidden and system entries are excluded. Order is unspecified --
    // callers sort.
    virtual HRESULT EnumerateEntries     (const std::wstring           & directory,
                                          std::vector<FileSystemEntry> & outEntries) = 0;

    // The same listing with hidden and system entries included, and each
    // entry's attributes set. A file system with no such attributes has no
    // such entries, so the default is the plain listing.
    virtual HRESULT EnumerateAllEntries  (const std::wstring           & directory,
                                          std::vector<FileSystemEntry> & outEntries)
    {
        return EnumerateEntries (directory, outEntries);
    }

    // One entry of a directory, as EnumerateAllEntries lists it. `outFound` is
    // false, and the result S_OK, when the directory has no such entry. The
    // default finds it in the full listing.
    virtual HRESULT FindEntry            (const std::wstring & directory,
                                          const std::wstring & name,
                                          FileSystemEntry    & outEntry,
                                          bool               & outFound)
    {
        HRESULT                       hr = S_OK;
        std::vector<FileSystemEntry>  entries;



        outEntry = FileSystemEntry();
        outFound = false;

        hr = EnumerateAllEntries (directory, entries);

        for (const FileSystemEntry & entry : entries)
        {
            if (!outFound && _wcsicmp (entry.name.c_str(), name.c_str()) == 0)
            {
                outEntry = entry;
                outFound = true;
            }
        }

        return hr;
    }

    // The file's read-only attribute (drives the write-protect toggle for
    // sector-image formats).
    // Get fails if the file does not exist; Set preserves every other
    // attribute bit.
    virtual HRESULT GetReadOnlyAttribute (const std::wstring & path,
                                          bool               & outReadOnly) = 0;
    virtual HRESULT SetReadOnlyAttribute (const std::wstring & path,
                                          bool                 readOnly) = 0;

    // The full path `path` is at once every junction and symbolic link in it
    // is followed. A file system with neither returns the path as it is.
    // Fails for a path that does not exist.
    virtual HRESULT ResolveFinalPath     (const std::wstring & path,
                                          std::wstring       & outPath)
    {
        outPath = path;

        return S_OK;
    }
};
