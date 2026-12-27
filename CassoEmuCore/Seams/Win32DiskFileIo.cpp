#include "Pch.h"
#include "Core/LongPath.h"

#include "Seams/Win32DiskFileIo.h"
#include "Core/PathResolver.h"
#include "Core/TextEncoding.h"
#include "DiskCheck/ThumbnailStore.h"

#pragma comment(lib, "cldapi.lib")





////////////////////////////////////////////////////////////////////////////////
//
//  Win32DiskFileIo::ReadAllBytes
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32DiskFileIo::ReadAllBytes (const std::string & path, std::vector<Byte> & outBytes)
{
    HRESULT        hr       = S_OK;
    std::wstring   widePath = LongPath::ToWin32 (path);
    HANDLE         file     = INVALID_HANDLE_VALUE;
    LARGE_INTEGER  size     = {};
    DWORD          read     = 0;
    BOOL           ok       = FALSE;



    //  THE REAL ERROR TRAVELS. This went through an ifstream and a CBR, which
    //  turned every failure into E_FAIL: a missing file, a locked one and a
    //  denied one all reached the user as "Unspecified error". CreateFileW
    //  and CWR carry the Win32 code out instead.
    //
    //  SHARING IS AS PERMISSIVE AS THE STREAM WAS. A stricter open here would
    //  refuse a mount while the command line or another emulator holds the
    //  file, which the old path allowed; only IsHeldByAnotherProcess opens
    //  exclusively, and it does so to ask that exact question.
    file = CreateFileW (widePath.c_str(), GENERIC_READ,
                        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    CWR (file != INVALID_HANDLE_VALUE);

    hr = HydrateIfPlaceholder (file);
    CHR (hr);

    ok = GetFileSizeEx (file, &size);
    CWR (ok);

    //  Nothing this reads is anywhere near 4 GB; a file that is cannot be a
    //  disk image, and says so rather than truncating.
    CBREx (size.QuadPart >= 0 && size.QuadPart <= MAXDWORD,
           HRESULT_FROM_WIN32 (ERROR_FILE_TOO_LARGE));

    outBytes.resize ((size_t) size.QuadPart);

    if (!outBytes.empty())
    {
        DWORD  want = (DWORD) outBytes.size();

        ok = ReadFile (file, outBytes.data(), want, &read, nullptr);
        CWR (ok);
        CBREx (read == want, HRESULT_FROM_WIN32 (ERROR_READ_FAULT));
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
//  Win32DiskFileIo::HydrateIfPlaceholder
//
//  A read of a file that is not on this PC downloads it implicitly, but some
//  failures of that download come back from ReadFile as bytes never filled
//  in. An explicit download returns the provider's error instead.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32DiskFileIo::HydrateIfPlaceholder (HANDLE file)
{
    HRESULT                     hr      = S_OK;
    FILE_ATTRIBUTE_TAG_INFO     info    = {};
    BOOL                        ok      = GetFileInformationByHandleEx (file, FileAttributeTagInfo, &info, sizeof (info));
    bool                        partial = ok && (info.FileAttributes & (FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS | FILE_ATTRIBUTE_OFFLINE)) != 0;
    LARGE_INTEGER               start   = {};
    LARGE_INTEGER               length  = {};



    BAIL_OUT_IF (!partial, S_OK);

    length.QuadPart = -1;

    hr = CfHydratePlaceholder (file, start, length, CF_HYDRATE_FLAG_NONE, nullptr);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32DiskFileIo::WriteAllBytes
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32DiskFileIo::WriteAllBytes (const std::string & path, const std::vector<Byte> & bytes)
{
    HRESULT       hr        = S_OK;
    std::wstring  widePath  = LongPath::ToWin32 (path);
    HANDLE        file      = INVALID_HANDLE_VALUE;
    DWORD         written   = 0;
    size_t        byteCount = bytes.size();
    BOOL          ok        = FALSE;



    //  THE REAL ERROR TRAVELS. Through an ofstream and a CBR, a folder that
    //  refused the file, a read-only target and a full disk all came out as
    //  E_FAIL, and the save-failure notice -- built to print the code and the
    //  system's own words for it -- said "0x80004005 Unspecified error" for a
    //  permission problem. CreateFileW and CWR hand the Win32 code out whole.
    file = CreateFileW (widePath.c_str(), GENERIC_WRITE,
                        FILE_SHARE_READ | FILE_SHARE_WRITE,
                        nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    CWR (file != INVALID_HANDLE_VALUE);

#if defined(_DEBUG) && defined(CASSO_DIAG_DISK_ABORT)
    // One of the two chosen interruption points, and it is absent from every
    // binary anyone builds without asking for it. See Win32DiskFileIo.h for the
    // command that asks.
    AbortWithPartialFileIfRequested (file, bytes);
#endif

    //  A disk image is a few hundred KB; a payload past 4 GB is a caller bug.
    CBRAEx (byteCount <= MAXDWORD, E_INVALIDARG);

    if (!bytes.empty())
    {
        ok = WriteFile (file, bytes.data(), (DWORD) byteCount, &written, nullptr);
        CWR (ok);
        CBREx (written == (DWORD) byteCount, HRESULT_FROM_WIN32 (ERROR_WRITE_FAULT));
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
//  Win32DiskFileIo::WriteAt
//
//  OPEN_EXISTING, so a path that is not there is an error rather than a new
//  file, and a write past the end fails rather than growing the file.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32DiskFileIo::WriteAt (const std::string & path, uint64_t offset, std::span<const Byte> bytes)
{
    HRESULT        hr       = S_OK;
    std::wstring   widePath = std::filesystem::path (path).wstring();
    HANDLE         file     = INVALID_HANDLE_VALUE;
    LARGE_INTEGER  size     = {};
    LARGE_INTEGER  at       = {};
    DWORD          written  = 0;
    size_t         count    = bytes.size();
    BOOL           ok       = FALSE;
    bool           fits     = false;



    CBRAEx (count <= MAXDWORD, E_INVALIDARG);

    file = CreateFileW (widePath.c_str(), GENERIC_WRITE | GENERIC_READ, FILE_SHARE_READ,
                        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    CWR (file != INVALID_HANDLE_VALUE);

    ok = GetFileSizeEx (file, &size);
    CWR (ok);

    fits = offset + count <= (uint64_t) size.QuadPart;
    CBREx (fits, HRESULT_FROM_WIN32 (ERROR_HANDLE_EOF));

    at.QuadPart = (LONGLONG) offset;

    ok = SetFilePointerEx (file, at, nullptr, FILE_BEGIN);
    CWR (ok);

    if (!bytes.empty())
    {
        ok = WriteFile (file, bytes.data(), (DWORD) count, &written, nullptr);
        CWR (ok);
        CBREx (written == (DWORD) count, HRESULT_FROM_WIN32 (ERROR_WRITE_FAULT));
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
//  Win32DiskFileIo::ReadAt
//
//  Exactly the bytes asked for, from an offset inside the file, or an error:
//  a range that runs past the end is refused rather than read short.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32DiskFileIo::ReadAt (const std::string & path, uint64_t offset, std::span<Byte> outBytes)
{
    HRESULT        hr       = S_OK;
    std::wstring   widePath = std::filesystem::path (path).wstring();
    HANDLE         file     = INVALID_HANDLE_VALUE;
    LARGE_INTEGER  size     = {};
    LARGE_INTEGER  at       = {};
    DWORD          read     = 0;
    size_t         count    = outBytes.size();
    BOOL           ok       = FALSE;
    bool           fits     = false;



    CBRAEx (count <= MAXDWORD, E_INVALIDARG);

    file = CreateFileW (widePath.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    CWR (file != INVALID_HANDLE_VALUE);

    ok = GetFileSizeEx (file, &size);
    CWR (ok);

    fits = offset + count <= (uint64_t) size.QuadPart;
    CBREx (fits, HRESULT_FROM_WIN32 (ERROR_HANDLE_EOF));

    at.QuadPart = (LONGLONG) offset;

    ok = SetFilePointerEx (file, at, nullptr, FILE_BEGIN);
    CWR (ok);

    if (!outBytes.empty())
    {
        ok = ReadFile (file, outBytes.data(), (DWORD) count, &read, nullptr);
        CWR (ok);
        CBREx (read == (DWORD) count, HRESULT_FROM_WIN32 (ERROR_HANDLE_EOF));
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
//  Win32DiskFileIo::Stat
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32DiskFileIo::Stat (const std::string & path, FileStamp & outStamp)
{
    HRESULT                     hr       = S_OK;
    WIN32_FILE_ATTRIBUTE_DATA   data     = {};
    std::wstring                widePath = LongPath::ToWin32 (path);
    BOOL                        ok       = FALSE;
    ULARGE_INTEGER              size     = {};
    ULARGE_INTEGER              written  = {};



    ok = GetFileAttributesExW (widePath.c_str(), GetFileExInfoStandard, &data);
    CWR (ok);

    size.LowPart     = data.nFileSizeLow;
    size.HighPart    = data.nFileSizeHigh;
    written.LowPart  = data.ftLastWriteTime.dwLowDateTime;
    written.HighPart = data.ftLastWriteTime.dwHighDateTime;

    outStamp.sizeBytes    = size.QuadPart;
    outStamp.modifiedUnix = (int64_t) written.QuadPart;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32DiskFileIo::Exists
//
////////////////////////////////////////////////////////////////////////////////

bool Win32DiskFileIo::Exists (const std::string & path)
{
    std::error_code  ec;



    return std::filesystem::exists (std::filesystem::path (LongPath::ToWin32 (path)), ec);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32DiskFileIo::ListFiles
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32DiskFileIo::ListFiles (const std::string & folder, std::vector<std::string> & outNames)
{
    HRESULT          hr = S_OK;
    std::error_code  ec;



    outNames.clear();

    for (std::filesystem::directory_iterator it (std::filesystem::path (folder), ec), end; !ec && it != end; it.increment (ec))
    {
        if (it->is_regular_file (ec))
        {
            outNames.push_back (it->path().filename().string());
        }
    }

    CBREx (!ec, HRESULT_FROM_WIN32 ((DWORD) ec.value()));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32DiskFileIo::ListFolders
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32DiskFileIo::ListFolders (const std::string & folder, std::vector<std::string> & outNames)
{
    HRESULT          hr = S_OK;
    std::error_code  ec;



    outNames.clear();

    for (std::filesystem::directory_iterator it (std::filesystem::path (folder), ec), end; !ec && it != end; it.increment (ec))
    {
        if (it->is_directory (ec))
        {
            outNames.push_back (it->path().filename().string());
        }
    }

    CBREx (!ec, HRESULT_FROM_WIN32 ((DWORD) ec.value()));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32DiskFileIo::IsFolder
//
////////////////////////////////////////////////////////////////////////////////

bool Win32DiskFileIo::IsFolder (const std::string & path)
{
    std::error_code  ec;



    return std::filesystem::is_directory (std::filesystem::path (path), ec);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32DiskFileIo::Remove
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32DiskFileIo::Remove (const std::string & path)
{
    std::error_code  ec;



    std::filesystem::remove (std::filesystem::path (path), ec);

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32DiskFileIo::CreateFolder
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32DiskFileIo::CreateFolder (const std::string & path)
{
    HRESULT          hr = S_OK;
    std::error_code  ec;



    std::filesystem::create_directories (std::filesystem::path (LongPath::ToWin32 (path)), ec);
    CBREx (!ec, HRESULT_FROM_WIN32 (ec.value()));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32DiskFileIo::ReplaceAtomically
//
//  MoveFileExW with REPLACE_EXISTING and WRITE_THROUGH, so the target is either
//  the old file or the new one, never a mixture. The new one's bytes survive a
//  power cut only when the temporary was flushed first, which DurableCommit
//  does.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32DiskFileIo::ReplaceAtomically (const std::string & tempPath, const std::string & targetPath)
{
    HRESULT       hr       = S_OK;
    std::wstring  wideTemp = LongPath::ToWin32 (tempPath);
    std::wstring  wideDest = LongPath::ToWin32 (targetPath);
    BOOL          ok       = FALSE;



#if defined(_DEBUG) && defined(CASSO_DIAG_DISK_ABORT)
    // The other interruption point, and the valuable one: the temporary is
    // whole, the target has not been touched, and nothing else has ever
    // exercised this instant in the real code. Absent unless deliberately
    // armed; see Win32DiskFileIo.h.
    AbortBeforeReplaceIfRequested();
#endif

    ok = MoveFileExW (wideTemp.c_str(), wideDest.c_str(),
                      MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    CWR (ok);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32DiskFileIo::FlushToStorage
//
//  FlushFileBuffers on a handle opened for writing, so the file's contents
//  reach the storage before a rename makes them the image.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32DiskFileIo::FlushToStorage (const std::string & path)
{
    HRESULT       hr     = S_OK;
    std::wstring  wide   = LongPath::ToWin32 (path);
    HANDLE        handle = INVALID_HANDLE_VALUE;
    BOOL          ok     = FALSE;



    handle = CreateFileW (wide.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    CWR (handle != INVALID_HANDLE_VALUE);

    ok = FlushFileBuffers (handle);
    CWR (ok);

Error:
    if (handle != INVALID_HANDLE_VALUE)
    {
        CloseHandle (handle);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32DiskFileIo::CopyFileMetadata
//
//  What a replace would otherwise lose: the hidden, system and
//  not-content-indexed attributes, the creation time, and the access control
//  list when the old file's is protected or has entries of its own. An
//  inherited list is left for the new file to inherit from its folder. A
//  disk image's thumbnail stream is copied as well.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32DiskFileIo::CopyFileMetadata (const std::string & fromPath, const std::string & toPath)
{
    static constexpr DWORD  kCopiedAttributes = FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_NOT_CONTENT_INDEXED;



    HRESULT                        hr       = S_OK;
    std::wstring                   wideFrom = LongPath::ToWin32 (fromPath);
    std::wstring                   wideTo   = LongPath::ToWin32 (toPath);
    WIN32_FILE_ATTRIBUTE_DATA      from     = {};
    DWORD                          toAttrs  = 0;
    HANDLE                         handle   = INVALID_HANDLE_VALUE;
    PACL                           dacl     = nullptr;
    PSECURITY_DESCRIPTOR           sd       = nullptr;
    SECURITY_DESCRIPTOR_CONTROL    control  = 0;
    DWORD                          revision = 0;
    DWORD                          error    = ERROR_SUCCESS;
    bool                           isOwn    = false;
    ACL_SIZE_INFORMATION           aclInfo  = {};
    DWORD                          i        = 0;
    void                         * ace      = nullptr;
    BOOL                           ok       = FALSE;
    HRESULT                        hrThumb  = S_OK;



    ok = GetFileAttributesExW (wideFrom.c_str(), GetFileExInfoStandard, &from);
    CWR (ok);

    //  A disk image's thumbnail, which is in a stream of the file.
    hrThumb = ThumbnailStore::CopyStream (std::filesystem::path (wideFrom), std::filesystem::path (wideTo));
    IGNORE_RETURN_VALUE (hrThumb, S_OK);

    toAttrs = GetFileAttributesW (wideTo.c_str());
    CWR (toAttrs != INVALID_FILE_ATTRIBUTES);

    ok = SetFileAttributesW (wideTo.c_str(), (toAttrs & ~kCopiedAttributes) | (from.dwFileAttributes & kCopiedAttributes));
    CWR (ok);

    handle = CreateFileW (wideTo.c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    CWR (handle != INVALID_HANDLE_VALUE);

    ok = SetFileTime (handle, &from.ftCreationTime, nullptr, nullptr);
    CWR (ok);

    error = GetNamedSecurityInfoW (wideFrom.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, &dacl, nullptr, &sd);
    CBREx (error == ERROR_SUCCESS, HRESULT_FROM_WIN32 (error));

    ok = GetSecurityDescriptorControl (sd, &control, &revision);
    CWR (ok);

    if (dacl != nullptr && GetAclInformation (dacl, &aclInfo, sizeof (aclInfo), AclSizeInformation))
    {
        for (i = 0; i < aclInfo.AceCount && !isOwn; i++)
        {
            isOwn = GetAce (dacl, i, &ace) && (static_cast<ACE_HEADER *> (ace)->AceFlags & INHERITED_ACE) == 0;
        }
    }

    if ((control & SE_DACL_PROTECTED) != 0 || isOwn)
    {
        error = SetNamedSecurityInfoW (wideTo.data(), SE_FILE_OBJECT,
                                       DACL_SECURITY_INFORMATION | (((control & SE_DACL_PROTECTED) != 0) ? PROTECTED_DACL_SECURITY_INFORMATION
                                                                                                         : UNPROTECTED_DACL_SECURITY_INFORMATION),
                                       nullptr, nullptr, dacl, nullptr);
        CBREx (error == ERROR_SUCCESS, HRESULT_FROM_WIN32 (error));
    }

Error:
    if (handle != INVALID_HANDLE_VALUE)
    {
        CloseHandle (handle);
    }

    if (sd != nullptr)
    {
        LocalFree (sd);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32DiskFileIo::RenameWithoutReplacing
//
//  MoveFileExW without REPLACE_EXISTING, which fails with
//  ERROR_ALREADY_EXISTS when the target is there, and with WRITE_THROUGH so
//  the rename is on the storage when this returns.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32DiskFileIo::RenameWithoutReplacing (const std::string & tempPath, const std::string & targetPath)
{
    HRESULT       hr       = S_OK;
    std::wstring  wideTemp = LongPath::ToWin32 (tempPath);
    std::wstring  wideDest = LongPath::ToWin32 (targetPath);
    BOOL          ok       = FALSE;



    ok = MoveFileExW (wideTemp.c_str(), wideDest.c_str(), MOVEFILE_WRITE_THROUGH);
    CWR (ok);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32DiskFileIo::IsHeldByAnotherProcess
//
//  Best effort by nature. It catches another TOOL holding the file -- an editor,
//  a sync client, another disk utility -- and it CANNOT catch this emulator,
//  which reads a mounted image and closes it rather than keeping a handle. The
//  help text must not imply otherwise.
//
////////////////////////////////////////////////////////////////////////////////

bool Win32DiskFileIo::IsHeldByAnotherProcess (const std::string & path)
{
    std::wstring  widePath = LongPath::ToWin32 (path);
    HANDLE        handle   = INVALID_HANDLE_VALUE;
    bool          held     = false;



    handle = CreateFileW (widePath.c_str(), GENERIC_READ, 0, nullptr,
                          OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);

    held = handle == INVALID_HANDLE_VALUE && GetLastError() == ERROR_SHARING_VIOLATION;

    if (handle != INVALID_HANDLE_VALUE)
    {
        CloseHandle (handle);
    }

    return held;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32DiskFileIo::WritePayloadToStandardOutput
//
//  THE _setmode CALL BELOW IS LOAD-BEARING. DO NOT REMOVE IT.
//
//  This platform opens a process's standard output in TEXT mode, so the runtime
//  rewrites every 0x0A byte on its way out as 0x0D 0x0A. Extracting a binary
//  that contains line-feed bytes would then deliver a longer file carrying
//  bytes that were never on the disk -- while reporting success.
//
//  Measured on the Merlin fixture disk: MAKE DUMP's payload is 589 bytes with
//  29 line feeds and no existing 0x0D 0x0A pair, so in text mode it arrives as
//  618. Those are the only two possible lengths, which is what makes the check
//  diagnostic; anything else means something other than the mode is wrong.
//
//  NO AUTOMATED TEST COVERS THIS, AND NONE CAN. The translation happens in the
//  runtime below the seam, so the in-memory substitute the unit tests use does
//  not perform it and a test written against it would pass whether or not this
//  call is here.
//
//  The narrower assertion -- "the handle is in binary mode before the write" --
//  is not available either, which is worth saying because it looks like the way
//  out. Querying or changing that mode inspects a console handle and mutates
//  real process state, both of which the test rules forbid outright. It would be
//  a bad trade regardless: this test framework runs everything in one process,
//  so a test flipping the mode would mutate state every other test shares.
//
//  The check is therefore the manual procedure in
//  specs/020-disk-file-access/quickstart.md, which also names the shell -- a
//  Windows PowerShell 5.1 redirect re-encodes the bytes and reports 1174,
//  which would read as a defect here rather than in the shell.
//
//  The mode is set here rather than once at startup because diagnostics and
//  listings are TEXT and want the translation -- switching globally would strip
//  the line endings that make them read correctly in a terminal.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32DiskFileIo::WritePayloadToStandardOutput (const std::vector<Byte> & bytes)
{
    HRESULT  hr       = S_OK;
    int      previous = -1;
    int      restored = -1;
    size_t   written  = 0;
    size_t   wanted   = bytes.size();



    // Flush whatever text is pending BEFORE switching modes, or it leaves under
    // the wrong one.
    fflush (stdout);

    previous = _setmode (_fileno (stdout), _O_BINARY);
    CBR (previous != -1);

    written = fwrite (bytes.data(), 1, wanted, stdout);
    fflush (stdout);

    // Restore the mode the stream actually had, so anything printed afterwards
    // -- a diagnostic, a trailing newline -- is translated the way text should
    // be. Putting back a hardcoded _O_TEXT would IMPOSE text mode rather than
    // restore, which is only indistinguishable while every caller happens to
    // start in text mode.
    restored = _setmode (_fileno (stdout), previous);

    // The payload result is the one the caller asked about, so it is checked
    // first; a stream left in the wrong mode matters, but not more than bytes
    // that did not arrive.
    CBR (written == wanted);
    CBR (restored != -1);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32DiskFileIo::IsAbortStageRequested
//
//  THE INTERRUPTION SWITCH FOR THE COMMIT PATH. Not in any binary that was not
//  deliberately built to carry it -- see Win32DiskFileIo.h for the command.
//
//  The guarantee this edge makes is that stopping the process partway through a
//  write leaves the image wholly old or wholly new and never a mixture. Proving
//  it from OUTSIDE was tried and does not work. Seventy attempts across two
//  methods -- polling, and a change watcher armed on the temporary's creation,
//  which fired on thirty-nine of forty tries -- never once ended with the
//  original still in place. Every kill landed after the replace, because the
//  window between the temporary's last byte and the rename is shorter than the
//  time this platform takes to stop a process from another one. That is
//  reassuring about how exposed the path is, and it demonstrates nothing
//  whatsoever about the instant in question, since the instant was never
//  reached.
//
//  So the interruption is raised from INSIDE the code under test, at a point
//  chosen rather than raced for.
//
//  THIS DOES NOT OVERLAP THE SUBSTITUTE FILE INTERFACE, and both are needed.
//  The substitute covers every DECISION above the seam -- the ordering, each
//  refusal, the cleanup rule -- deterministically, in the test assembly, over
//  nothing real. What it structurally cannot cover is this class: the
//  property at stake is what a REAL file on a REAL filesystem looks like once
//  the process has stopped existing. A substitute that recorded the right intentions in memory
//  would pass either way.
//
//  IT CANNOT EXIST UNLESS SOMEBODY ASKED FOR IT. The declarations, these
//  definitions and both call sites are gated on a define no project
//  configuration sets, so a stock build has no code to reach and not even the
//  strings that name the stages -- the switch is a compile-time absence, not a
//  runtime flag that happens to be off. Setting the environment variable
//  against such a binary does nothing, because there is nothing there to read
//  it, and that is what stops a forgotten setx from quietly aborting every
//  write on somebody's machine.
//
////////////////////////////////////////////////////////////////////////////////

#if defined(_DEBUG) && defined(CASSO_DIAG_DISK_ABORT)

bool Win32DiskFileIo::IsAbortStageRequested (const wchar_t * stage)
{
    constexpr DWORD       kMaxStageLength = 32;
    std::vector<wchar_t>  buffer (kMaxStageLength, L'\0');
    DWORD                 length          = 0;
    std::wstring          requested;
    bool                  matches         = false;



    length = GetEnvironmentVariableW (kpszAbortVariable, buffer.data(), kMaxStageLength);

    // Absent yields zero, and a value too long for the buffer yields the size
    // it would need while leaving the buffer empty. Neither names a stage, and
    // treating the second as a match would fire on a truncation.
    if (length > 0 && length < kMaxStageLength)
    {
        requested.assign (buffer.data(), length);
    }

    matches = !requested.empty() && requested == stage;

    return matches;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32DiskFileIo::AbortWithPartialFileIfRequested
//
//  The lesser of the two points: stop with a half-written temporary sitting
//  beside the image. Half the bytes are flushed to the filesystem rather than
//  left in a buffer, because a buffer that never drains would leave an EMPTY
//  file behind and that is a different case -- a reader can tell a
//  zero-length file is unfinished, and a short one it cannot.
//
////////////////////////////////////////////////////////////////////////////////

void Win32DiskFileIo::AbortWithPartialFileIfRequested (
    HANDLE                     file,
    const std::vector<Byte>  & bytes)
{
    constexpr size_t  kPartDivisor = 2;
    bool              requested    = false;
    size_t            partial      = 0;
    DWORD             written      = 0;



    requested = IsAbortStageRequested (kpszStageDuringWrite);

    if (!requested)
    {
        return;
    }

    partial = bytes.size() / kPartDivisor;

    WriteFile (file, bytes.data(), (DWORD) partial, &written, nullptr);
    FlushFileBuffers (file);

    AbortProcessNow (kpszStageDuringWrite);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32DiskFileIo::AbortBeforeReplaceIfRequested
//
//  The point worth having. The temporary is complete and flushed -- the stream
//  that wrote it was destroyed when the write returned -- and the target has
//  not been touched. Everything the guarantee claims is riding on the single
//  step that has not happened yet.
//
////////////////////////////////////////////////////////////////////////////////

void Win32DiskFileIo::AbortBeforeReplaceIfRequested()
{
    bool  requested = false;



    requested = IsAbortStageRequested (kpszStageBeforeSwap);

    if (requested)
    {
        AbortProcessNow (kpszStageBeforeSwap);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32DiskFileIo::AbortProcessNow
//
//  A HARD STOP, DELIBERATELY. No unwinding, no destructors, no atexit, no
//  stream flushed on the way out -- because that is what a crash is, and a
//  tidier exit would let exactly the cleanup this exercise is meant to do
//  without run anyway and prove nothing.
//
//  The line on standard error is written and flushed FIRST, since after this
//  call there is no process to write it. It is what tells an operator the stop
//  was the switch firing rather than the tool falling over on its own; the exit
//  code says the same thing to a script.
//
////////////////////////////////////////////////////////////////////////////////

void Win32DiskFileIo::AbortProcessNow (const wchar_t * stage)
{
    constexpr UINT  kAbortExitCode = 0xDEAD;



    fprintf (stderr, "disk: stopping hard at '%ls' -- debug interruption switch\n", stage);
    fflush (stderr);

    TerminateProcess (GetCurrentProcess(), kAbortExitCode);
}

#endif





////////////////////////////////////////////////////////////////////////////////
//
//  Win32DiskFileIo::GetWorkingDirectory
//
////////////////////////////////////////////////////////////////////////////////

std::string Win32DiskFileIo::GetWorkingDirectory() const
{
    return PathResolver::GetWorkingDirectory().string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32DiskFileIo::SetReadOnly
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32DiskFileIo::SetReadOnly (const std::string & path, bool readOnly)
{
    HRESULT       hr    = S_OK;
    std::wstring  wide  = TextEncoding::NarrowToWide (path);
    DWORD         attrs = GetFileAttributesW (wide.c_str());
    BOOL          isSet = FALSE;



    CWR (attrs != INVALID_FILE_ATTRIBUTES);

    isSet = SetFileAttributesW (wide.c_str(), readOnly ? (attrs | FILE_ATTRIBUTE_READONLY) : (attrs & ~(DWORD) FILE_ATTRIBUTE_READONLY));
    CWR (isSet);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32DiskFileIo::SetHidden
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32DiskFileIo::SetHidden (const std::string & path, bool hidden)
{
    HRESULT       hr    = S_OK;
    std::wstring  wide  = TextEncoding::NarrowToWide (path);
    DWORD         attrs = GetFileAttributesW (wide.c_str());
    BOOL          isSet = FALSE;



    CWR (attrs != INVALID_FILE_ATTRIBUTES);

    isSet = SetFileAttributesW (wide.c_str(), hidden ? (attrs | FILE_ATTRIBUTE_HIDDEN) : (attrs & ~(DWORD) FILE_ATTRIBUTE_HIDDEN));
    CWR (isSet);

Error:
    return hr;
}
