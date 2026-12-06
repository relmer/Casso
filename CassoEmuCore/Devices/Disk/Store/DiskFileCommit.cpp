#include "Pch.h"
#include "Core/LongPath.h"

#include "Devices/Disk/Store/DiskFileCommit.h"
#include "Devices/Disk/CommitPlan.h"
#include "Devices/Disk/DurableCommit.h"
#include "Seams/Win32DiskFileIo.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileCommit::WriteFileAtomically
//
//  DurableCommit over the real file system, for a caller with no store: the
//  bytes go to a sibling temporary, which is flushed to storage and then
//  replaces the target in one step.
//
//  THE TEMPORARY'S NAME HAS THIS PROCESS'S INVOCATION TAG, and an existing
//  name is stepped past. With a fixed suffix, two emulators with one image
//  mounted wrote into each other's temporary, and one renamed the other's
//  bytes over the target. Reusing the temporary of a writer killed mid-commit
//  would append this image to the remains of that one.
//
//  EACH FAILURE RETURNS ITS WIN32 CODE. The save-failure notice prints the code
//  and the system's text for it, so a folder without write access, a read-only
//  target and a full disk each report a distinct code, never E_FAIL.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFileCommit::WriteFileAtomically (const string & path, const vector<Byte> & bytes)
{
    HRESULT               hr       = S_OK;
    bool                  hasPath  = !path.empty();
    Win32DiskFileIo       fileIo;
    CommitPlan::Progress  progress = {};



    CBRAEx (hasPath, E_INVALIDARG);

    hr = DurableCommit::Commit (fileIo, path, bytes, GetInvocationTag(), CommitMode::Replace, progress);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileCommit::ReadFileBytes
//
//  Reads a whole file. Reports failure rather than returning a short buffer:
//  a caller that cannot tell a truncated read from a small file will happily
//  write the truncation back.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFileCommit::ReadFileBytes (const string & path, vector<Byte> & bytes)
{
    HRESULT     hr      = S_OK;
    bool        hasPath = !path.empty();
    bool        fileOk  = false;
    bool        readOk  = false;
    streamsize  size    = 0;



    CBRAEx (hasPath, E_INVALIDARG);

    {
        ifstream  file (fs::path (LongPath::ToWin32 (path)), ios::binary | ios::ate);

        fileOk = file.good();
        CBR (fileOk);

        size = file.tellg();
        CBR (size >= 0);

        file.seekg (0, ios::beg);
        bytes.resize (static_cast<size_t> (size));

        if (size > 0)
        {
            file.read (reinterpret_cast<char *> (bytes.data()),
                       static_cast<streamsize> (size));

            readOk = (file.gcount() == size);
            CBR (readOk);
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileCommit::GetCommitTemporaryPath
//
//  Where a commit of `path` writes before it renames.
//
////////////////////////////////////////////////////////////////////////////////

string DiskFileCommit::GetCommitTemporaryPath (const string & path, unsigned attempt)
{
    return CommitPlan::GetTemporaryPath (path, GetInvocationTag(), attempt);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileCommit::GetInvocationTag
//
//  ONE INVOCATION TAG FOR THE WHOLE PROCESS, taken once. Two emulators get
//  different tags and therefore different names; two flushes inside one
//  emulator get the same tag and are separated by the attempt counter and the
//  existence check, which is enough because they cannot overlap -- every flush
//  runs on the one thread that owns disk writes.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t DiskFileCommit::GetInvocationTag()
{
    static const uint64_t  s_kInvocationTag = CommitPlan::NextInvocationTag();



    return s_kInvocationTag;
}
