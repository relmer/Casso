#include "Pch.h"
#include "Core/LongPath.h"

#include "Config/Win32FileSystem.h"





//  Numbers each temp file WriteAllText stages, so two writes beside one
//  target never share a temp file.
static std::atomic<unsigned>  s_tempCounter { 0 };





////////////////////////////////////////////////////////////////////////////////
//
//  ReadAllText
//
//  Reads the entire file content as raw bytes (no encoding
//  conversion). Caller is responsible for any UTF-8 BOM / line
//  ending normalization — see MachineConfigUpgrade::NormalizeBytes.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32FileSystem::ReadAllText (
    const std::wstring  & path,
    std::string         & outContent)
{
    HRESULT        hr            = S_OK;
    HANDLE         hFile         = INVALID_HANDLE_VALUE;
    LARGE_INTEGER  size          = {};
    DWORD          bytesRead     = 0;
    BOOL           fGotSize      = FALSE;
    BOOL           fGotBytes     = FALSE;
    DWORD          waited        = 0;
    bool           busy          = false;



    outContent.clear();

    //  FILE_SHARE_DELETE lets another Casso replace the file while it is read.
    do
    {
        hFile = CreateFileW (path.c_str(),
                             GENERIC_READ,
                             FILE_SHARE_READ | FILE_SHARE_DELETE,
                             nullptr,
                             OPEN_EXISTING,
                             FILE_ATTRIBUTE_NORMAL,
                             nullptr);

        busy = hFile == INVALID_HANDLE_VALUE && IsBusyError (GetLastError()) && waited < kBusyRetryMs;

        if (busy)
        {
            Sleep (kBusyRetryStep);
            waited += kBusyRetryStep;
        }
    }
    while (busy);

    CWR (hFile != INVALID_HANDLE_VALUE);

    fGotSize = GetFileSizeEx (hFile, &size);
    CWR (fGotSize);

    // We don't support files >2GB through this path — they're never
    // going to be configs.
    CBREx (size.QuadPart <= 0x7FFFFFFF, E_BOUNDS);

    if (size.QuadPart > 0)
    {
        outContent.resize (static_cast<size_t> (size.QuadPart));

        fGotBytes = ReadFile (hFile,
                              outContent.data(),
                              static_cast<DWORD> (size.QuadPart),
                              &bytesRead,
                              nullptr);

        CWR (fGotBytes);
        CBR (bytesRead == size.QuadPart);
    }


Error:
    if (hFile != INVALID_HANDLE_VALUE)
    {
        CloseHandle (hFile);
    }

    if (FAILED (hr))
    {
        outContent.clear();
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsBusyError
//
////////////////////////////////////////////////////////////////////////////////

bool Win32FileSystem::IsBusyError (DWORD error)
{
    return error == ERROR_SHARING_VIOLATION || error == ERROR_ACCESS_DENIED || error == ERROR_LOCK_VIOLATION;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteAllText
//
//  Atomic write: stages content into a sibling temp file, then
//  uses MoveFileExW(MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)
//  to swap it into place. A read of `path` between the CreateFileW and
//  the MoveFileExW returns the prior content, and after the move the new
//  content. The temp file's name has this process's id and a counter in it,
//  and the file is opened with CREATE_NEW, so a file of the user's beside
//  the target, such as one ending in .tmp, is never written over or deleted.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32FileSystem::WriteAllText (
    const std::wstring  & path,
    const std::string   & content)
{
    constexpr int  kMaxTempAttempts = 16;



    HRESULT          hr             = S_OK;
    HANDLE           hTemp          = INVALID_HANDLE_VALUE;
    DWORD            bytesWritten   = 0;
    BOOL             fWrote         = FALSE;
    BOOL             fMoved         = FALSE;
    std::wstring     tempPath;
    std::wstring     parentDir;
    size_t           lastSep        = 0;
    size_t           contentSize    = 0;
    bool             created        = false;
    bool             taken          = false;
    bool             busy           = false;
    int              attempt        = 0;
    DWORD            waited         = 0;
    std::error_code  ec;



    // Ensure parent directory exists. create_directories returns
    // false (and sets ec) when the directory already exists, which
    // we treat as success.
    lastSep = path.find_last_of (L"\\/");

    if (lastSep != std::wstring::npos)
    {
        parentDir = path.substr (0, lastSep);
        std::filesystem::create_directories (parentDir, ec);
    }

    //  A name that is taken, as by another write in flight, is passed over.
    do
    {
        tempPath = std::format (L"{}.{}-{}.tmp", path, GetCurrentProcessId(), s_tempCounter++);
        hTemp    = CreateFileW (tempPath.c_str(),
                                GENERIC_WRITE,
                                0,
                                nullptr,
                                CREATE_NEW,
                                FILE_ATTRIBUTE_NORMAL,
                                nullptr);

        taken = hTemp == INVALID_HANDLE_VALUE && GetLastError() == ERROR_FILE_EXISTS;
        attempt++;
    }
    while (taken && attempt < kMaxTempAttempts);

    CWR (hTemp != INVALID_HANDLE_VALUE);
    created = true;

    if (!content.empty())
    {
        fWrote = WriteFile (hTemp,
                            content.data(),
                            static_cast<DWORD> (content.size()),
                            &bytesWritten,
                            nullptr);

        CWR (fWrote);

        contentSize = content.size();
        CBR (bytesWritten == contentSize);
    }

    CloseHandle (hTemp);
    hTemp = INVALID_HANDLE_VALUE;

    //  Windows denies the replace while another process has the target
    //  open, as another Casso does for a moment while it reads it.
    do
    {
        fMoved = MoveFileExW (tempPath.c_str(),
                              path.c_str(),
                              MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);

        busy = !fMoved && IsBusyError (GetLastError()) && waited < kBusyRetryMs;

        if (busy)
        {
            Sleep (kBusyRetryStep);
            waited += kBusyRetryStep;
        }
    }
    while (busy);

    CWR (fMoved);


Error:
    if (hTemp != INVALID_HANDLE_VALUE)
    {
        CloseHandle (hTemp);
    }

    if (FAILED (hr) && created)
    {
        // Best-effort temp cleanup; don't override hr.
        DeleteFileW (tempPath.c_str());
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32FileSystem::AppendAllText
//
//  The bytes are written at the end of the file in place, so an append
//  writes only `content`, not the whole file.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32FileSystem::AppendAllText (
    const std::wstring  & path,
    const std::string   & content)
{
    HRESULT  hr           = S_OK;
    HANDLE   file         = INVALID_HANDLE_VALUE;
    DWORD    bytesWritten = 0;
    BOOL     fWrote       = FALSE;
    bool     isWhole      = false;



    file = CreateFileW (path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    CWR (file != INVALID_HANDLE_VALUE);

    if (!content.empty())
    {
        fWrote = WriteFile (file, content.data(), static_cast<DWORD> (content.size()), &bytesWritten, nullptr);
        CWR (fWrote);

        isWhole = bytesWritten == content.size();
        CBR (isWhole);
    }

Error:
    if (file != INVALID_HANDLE_VALUE)
    {
        CloseHandle (file);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetLockName
//
//  A path is longer than a mutex name can be, and has backslashes, which a
//  mutex name can't. So the name is an FNV-1a hash of the path in lower case.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring Win32FileSystem::GetLockName (const std::wstring & path)
{
    constexpr uint64_t  kFnvOffset = 14695981039346656037ull;
    constexpr uint64_t  kFnvPrime  = 1099511628211ull;



    uint64_t  hash = kFnvOffset;



    for (wchar_t ch : path)
    {
        hash ^= (uint64_t) towlower (ch == L'/' ? L'\\' : ch);
        hash *= kFnvPrime;
    }

    return std::format (L"Local\\Casso-File-{:016x}", hash);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunLocked
//
//  Uses a mutex, so the lock is released when its process ends, and one thread
//  can take it twice. An abandoned mutex is as good as a free one here, since
//  WriteAllText replaces a file whole.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32FileSystem::RunLocked (
    const std::wstring             & path,
    const std::function<HRESULT()> & work)
{
    HRESULT  hr       = S_OK;
    HANDLE   lock     = nullptr;
    DWORD    waited   = WAIT_FAILED;
    bool     isLocked = false;



    lock = CreateMutexW (nullptr, FALSE, GetLockName (path).c_str());
    CWR (lock != nullptr);

    waited   = WaitForSingleObject (lock, kLockTimeoutMs);
    isLocked = waited == WAIT_OBJECT_0 || waited == WAIT_ABANDONED;
    CBREx (isLocked, HRESULT_FROM_WIN32 (ERROR_TIMEOUT));

    hr = work();
    CHR (hr);

Error:
    if (isLocked)
    {
        ReleaseMutex (lock);
    }

    if (lock != nullptr)
    {
        CloseHandle (lock);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Exists
//
////////////////////////////////////////////////////////////////////////////////

bool Win32FileSystem::Exists (const std::wstring & path)
{
    DWORD  attrs = GetFileAttributesW (LongPath::ToWin32 (path).c_str());



    // A directory at this path is NOT an existing file -- callers are asking
    // whether they can open it for reading.
    return attrs != INVALID_FILE_ATTRIBUTES
        && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DirectoryExists
//
////////////////////////////////////////////////////////////////////////////////

bool Win32FileSystem::DirectoryExists (const std::wstring & path)
{
    DWORD  attrs = GetFileAttributesW (path.c_str());



    return attrs != INVALID_FILE_ATTRIBUTES
        && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeDirectory
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32FileSystem::MakeDirectory (const std::wstring & path)
{
    BOOL   created = CreateDirectoryW (path.c_str(), nullptr);
    DWORD  error   = created ? ERROR_SUCCESS : GetLastError();
    bool   there   = created || (error == ERROR_ALREADY_EXISTS && DirectoryExists (path));



    return there ? S_OK : HRESULT_FROM_WIN32 (error);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Delete
//
//  Idempotent — succeeds (S_OK) when the file is already absent.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32FileSystem::Delete (const std::wstring & path)
{
    HRESULT  hr    = S_OK;
    BOOL     fDel  = FALSE;
    DWORD    err   = 0;



    fDel = DeleteFileW (path.c_str());

    if (!fDel)
    {
        err = GetLastError();

        // Already gone — treated as success.
        if (err != ERROR_FILE_NOT_FOUND && err != ERROR_PATH_NOT_FOUND)
        {
            hr = HRESULT_FROM_WIN32 (err);
        }
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EnumerateFiles
//
//  Non-recursive listing. Reports only regular files; "." / ".." /
//  subdirectories are skipped.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32FileSystem::EnumerateFiles (
    const std::wstring         & directory,
    std::vector<std::wstring>  & outFilenames)
{
    HRESULT          hr           = S_OK;
    HANDLE           hFind        = INVALID_HANDLE_VALUE;
    WIN32_FIND_DATAW findData     = {};
    std::wstring     pattern;
    DWORD            err          = 0;



    outFilenames.clear();

    // An empty directory is the current one, as a relative path read from it
    // is; "\*" alone would list the root of the current drive.
    pattern = directory.empty() ? std::wstring (L"*") : directory + L"\\*";

    hFind = FindFirstFileW (pattern.c_str(), &findData);

    if (hFind == INVALID_HANDLE_VALUE)
    {
        err = GetLastError();

        // ERROR_FILE_NOT_FOUND == directory exists but is empty.
        CBRF (err == ERROR_FILE_NOT_FOUND,
              hr = HRESULT_FROM_WIN32 (err));

        // Empty directory -- fall through with empty outFilenames.

        BAIL_OUT_IF (true, S_OK);
    }

    do
    {
        if ((findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
        {
            continue;
        }

        outFilenames.push_back (findData.cFileName);
    }
    while (FindNextFileW (hFind, &findData));


Error:
    if (hFind != INVALID_HANDLE_VALUE)
    {
        FindClose (hFind);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EnumerateDirectories
//
//  Non-recursive listing of sub-directories under `directory`. Skips
//  "." / ".." and regular files. Mirrors EnumerateFiles' error
//  convention: empty (S_OK) when the directory exists but holds no
//  sub-dirs; ERROR_PATH_NOT_FOUND (wrapped) when the directory
//  itself is missing.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32FileSystem::EnumerateDirectories (
    const std::wstring         & directory,
    std::vector<std::wstring>  & outDirNames)
{
    HRESULT          hr           = S_OK;
    HANDLE           hFind        = INVALID_HANDLE_VALUE;
    WIN32_FIND_DATAW findData     = {};
    std::wstring     pattern;
    DWORD            err          = 0;



    outDirNames.clear();

    // An empty directory is the current one, as a relative path read from it
    // is; "\*" alone would list the root of the current drive.
    pattern = directory.empty() ? std::wstring (L"*") : directory + L"\\*";

    hFind = FindFirstFileW (pattern.c_str(), &findData);

    if (hFind == INVALID_HANDLE_VALUE)
    {
        err = GetLastError();

        // No matches at all means an empty directory, which is a valid answer
        // (outDirNames is already cleared). Anything else is a real failure.
        CBRF (err == ERROR_FILE_NOT_FOUND,
              hr = HRESULT_FROM_WIN32 (err));

        BAIL_OUT_IF (true, S_OK);
    }

    do
    {
        if ((findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
        {
            continue;
        }

        // Skip "." and ".."
        if (findData.cFileName[0] == L'.' &&
            (findData.cFileName[1] == L'\0' ||
             (findData.cFileName[1] == L'.' && findData.cFileName[2] == L'\0')))
        {
            continue;
        }

        outDirNames.push_back (findData.cFileName);
    }
    while (FindNextFileW (hFind, &findData));


Error:
    if (hFind != INVALID_HANDLE_VALUE)
    {
        FindClose (hFind);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EnumerateEntries
//
//  Hidden and system entries are excluded here, at the Win32 layer, so every
//  consumer that does not ask for them sees the same filtered view.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32FileSystem::EnumerateEntries (
    const std::wstring            & directory,
    std::vector<FileSystemEntry>  & outEntries)
{
    return ListEntries (directory, false, outEntries);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EnumerateAllEntries
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32FileSystem::EnumerateAllEntries (
    const std::wstring            & directory,
    std::vector<FileSystemEntry>  & outEntries)
{
    return ListEntries (directory, true, outEntries);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ListEntries
//
//  Non-recursive listing of files AND sub-directories with metadata.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32FileSystem::ListEntries (
    const std::wstring            & directory,
    bool                            includeHidden,
    std::vector<FileSystemEntry>  & outEntries)
{
    HRESULT           hr       = S_OK;
    HANDLE            hFind    = INVALID_HANDLE_VALUE;
    WIN32_FIND_DATAW  findData = {};
    std::wstring      pattern;
    DWORD             err      = 0;



    outEntries.clear();

    // An empty directory is the current one, as a relative path read from it
    // is; "\*" alone would list the root of the current drive.
    pattern = directory.empty() ? std::wstring (L"*") : directory + L"\\*";

    hFind = FindFirstFileW (pattern.c_str(), &findData);

    if (hFind == INVALID_HANDLE_VALUE)
    {
        err = GetLastError();

        // No matches at all means an empty directory, which is a valid answer
        // (outEntries is already cleared). Anything else is a real failure.
        CBRF (err == ERROR_FILE_NOT_FOUND,
              hr = HRESULT_FROM_WIN32 (err));

        BAIL_OUT_IF (true, S_OK);
    }

    do
    {
        if (!includeHidden && (findData.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) != 0)
        {
            continue;
        }

        // Skip "." and ".."
        if (findData.cFileName[0] == L'.' &&
            (findData.cFileName[1] == L'\0' ||
             (findData.cFileName[1] == L'.' && findData.cFileName[2] == L'\0')))
        {
            continue;
        }

        outEntries.push_back (MakeEntry (findData));
    }
    while (FindNextFileW (hFind, &findData));


Error:
    if (hFind != INVALID_HANDLE_VALUE)
    {
        FindClose (hFind);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeEntry
//
//  modifiedUnix converts the FILETIME last-write stamp (100ns ticks since
//  1601, converted to seconds) to Unix seconds.
//
////////////////////////////////////////////////////////////////////////////////

FileSystemEntry Win32FileSystem::MakeEntry (const WIN32_FIND_DATAW & findData)
{
    // FILETIME epoch (1601-01-01) to Unix epoch (1970-01-01), in seconds.
    constexpr int64_t  kFiletimeToUnixSeconds  = 11644473600LL;
    constexpr int64_t  kFiletimeTicksPerSecond = 10000000LL;
    FileSystemEntry    entry;
    ULARGE_INTEGER     size                    = {};
    ULARGE_INTEGER     ticks                   = {};



    size.LowPart   = findData.nFileSizeLow;
    size.HighPart  = findData.nFileSizeHigh;
    ticks.LowPart  = findData.ftLastWriteTime.dwLowDateTime;
    ticks.HighPart = findData.ftLastWriteTime.dwHighDateTime;

    entry.name         = findData.cFileName;
    entry.isFolder     = (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    entry.sizeBytes    = entry.isFolder ? 0 : size.QuadPart;
    entry.modifiedUnix = (int64_t) (ticks.QuadPart / kFiletimeTicksPerSecond)
                       - kFiletimeToUnixSeconds;
    entry.isHidden     = (findData.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN)     != 0;
    entry.isSystem     = (findData.dwFileAttributes & FILE_ATTRIBUTE_SYSTEM)     != 0;
    entry.isCompressed = (findData.dwFileAttributes & FILE_ATTRIBUTE_COMPRESSED) != 0;
    entry.isEncrypted  = (findData.dwFileAttributes & FILE_ATTRIBUTE_ENCRYPTED)  != 0;
    entry.isReadOnly   = (findData.dwFileAttributes & FILE_ATTRIBUTE_READONLY)   != 0;

    return entry;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindEntry
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32FileSystem::FindEntry (
    const std::wstring  & directory,
    const std::wstring  & name,
    FileSystemEntry     & outEntry,
    bool                & outFound)
{
    HRESULT           hr       = S_OK;
    HANDLE            hFind    = INVALID_HANDLE_VALUE;
    WIN32_FIND_DATAW  findData = {};
    std::wstring      path     = (std::filesystem::path (directory) / name).wstring();
    DWORD             err      = 0;



    outEntry = FileSystemEntry();
    outFound = false;

    hFind = FindFirstFileW (path.c_str(), &findData);

    if (hFind == INVALID_HANDLE_VALUE)
    {
        err = GetLastError();

        CBRF (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND,
              hr = HRESULT_FROM_WIN32 (err));

        BAIL_OUT_IF (true, S_OK);
    }

    outEntry = MakeEntry (findData);
    outFound = true;

Error:
    if (hFind != INVALID_HANDLE_VALUE)
    {
        FindClose (hFind);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetReadOnlyAttribute
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32FileSystem::GetReadOnlyAttribute (
    const std::wstring  & path,
    bool                & outReadOnly)
{
    HRESULT  hr    = S_OK;
    DWORD    attrs = 0;



    outReadOnly = false;

    attrs = GetFileAttributesW (LongPath::ToWin32 (path).c_str());
    CWR (attrs != INVALID_FILE_ATTRIBUTES);

    outReadOnly = (attrs & FILE_ATTRIBUTE_READONLY) != 0;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetReadOnlyAttribute
//
//  Preserves every attribute bit other than READONLY. Idempotent -- setting
//  the bit to its current value succeeds without a write.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32FileSystem::SetReadOnlyAttribute (
    const std::wstring  & path,
    bool                  readOnly)
{
    HRESULT  hr       = S_OK;
    DWORD    attrs    = 0;
    DWORD    newAttrs = 0;
    BOOL     fSet     = FALSE;



    attrs = GetFileAttributesW (LongPath::ToWin32 (path).c_str());
    CWR (attrs != INVALID_FILE_ATTRIBUTES);

    newAttrs = readOnly ? (attrs | FILE_ATTRIBUTE_READONLY)
                        : (attrs & ~(DWORD) FILE_ATTRIBUTE_READONLY);

    if (newAttrs != attrs)
    {
        fSet = SetFileAttributesW (LongPath::ToWin32 (path).c_str(), newAttrs);
        CWR (fSet);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32FileSystem::ResolveFinalPath
//
//  Opened with backup semantics, so a folder opens as a file does, and with
//  no access, so a file open elsewhere does not get in the way. The "\\?\"
//  prefix of the result is removed.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32FileSystem::ResolveFinalPath (
    const std::wstring  & path,
    std::wstring        & outPath)
{
    HRESULT       hr     = S_OK;
    HANDLE        handle = INVALID_HANDLE_VALUE;
    DWORD         length = 0;
    bool          fits   = false;
    std::wstring  final (MAX_PATH, L'\0');



    handle = CreateFileW (path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                          nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    CWR (handle != INVALID_HANDLE_VALUE);

    length = GetFinalPathNameByHandleW (handle, final.data(), (DWORD) final.size(), FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    CWR (length != 0);

    if (length >= final.size())
    {
        final.resize (length + 1);
        length = GetFinalPathNameByHandleW (handle, final.data(), (DWORD) final.size(), FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
        fits   = length != 0 && length < final.size();
        CWR (fits);
    }

    final.resize (length);

    if (final.starts_with (L"\\\\?\\UNC\\"))
    {
        final = L"\\\\" + final.substr (8);
    }
    else if (final.starts_with (L"\\\\?\\"))
    {
        final = final.substr (4);
    }

    outPath = final;

Error:
    if (handle != INVALID_HANDLE_VALUE)
    {
        CloseHandle (handle);
    }

    return hr;
}
