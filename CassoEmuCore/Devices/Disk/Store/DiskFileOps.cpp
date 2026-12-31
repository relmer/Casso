#include "Pch.h"
#include "Core/LongPath.h"

#include "Devices/Disk/Store/DiskFileOps.h"
#include "Devices/Disk/Store/BayFileAccess.h"
#include "Devices/Disk/Store/DiskFileCommit.h"
#include "Devices/Disk/CommitPlan.h"
#include "Devices/Disk/PreservedCopy.h"
#include "Core/PathResolver.h"
#include "Seams/Win32DiskFileIo.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileOps::Commit
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFileOps::Commit (const std::string & path, const std::vector<Byte> & bytes, CommitMode mode) const
{
    HRESULT               hr       = S_OK;
    Win32DiskFileIo       localIo;
    IDiskFileIo         & io       = (fileIo != nullptr) ? *fileIo : localIo;
    CommitPlan::Progress  progress = {};



    if (flushSink)
    {
        hr = flushSink (path, bytes);
        CHR (hr);
    }
    else
    {
        hr = DurableCommit::Commit (io, path, bytes, DiskFileCommit::GetInvocationTag(), mode, progress);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileOps::Read
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFileOps::Read (const std::string & path, std::vector<Byte> & outBytes) const
{
    HRESULT  hr = S_OK;



    if (imageReader)
    {
        hr = imageReader (path, outBytes);
        CHR (hr);
        BAIL_OUT_IF (true, S_OK);
    }

    hr = DiskFileCommit::ReadFileBytes (path, outBytes);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileOps::ReadIdentity
//
////////////////////////////////////////////////////////////////////////////////

ImageIdentity DiskFileOps::ReadIdentity (const std::string & path) const
{
    if (identityReader)
    {
        return identityReader (path);
    }

    return ImageIdentity::ReadFromFileSystem (path);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileOps::Exists
//
////////////////////////////////////////////////////////////////////////////////

bool DiskFileOps::Exists (const std::string & path) const
{
    std::error_code  ec;



    if (fileIo != nullptr)
    {
        return fileIo->Exists (path);
    }

    return fs::exists (fs::path (LongPath::ToWin32 (path)), ec);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileOps::GetFullPath
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskFileOps::GetFullPath (const std::string & path) const
{
    Win32DiskFileIo      localIo;
    const IDiskFileIo  & io      = (fileIo != nullptr) ? *fileIo : localIo;



    return PathResolver::MakeAbsolutePath (path, io.GetWorkingDirectory());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileOps::FindFreePreservedPath
//
//  THE COLLISION LOOP IS NOT OPTIONAL. Two conflicts on one image inside a
//  second is exactly what a build loop produces, and with the one-second
//  stamp alone the second copy would overwrite the first.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFileOps::FindFreePreservedPath (const std::string & imagePath, const std::string & stamp, std::string & outPath) const
{
    HRESULT  hr      = S_OK;
    bool     isFree  = false;
    int      attempt = 0;



    for (attempt = 0; attempt < PreservedCopy::kMaxAttempts; attempt++)
    {
        std::string  candidate = PreservedCopy::MakePath (imagePath, stamp, attempt);

        if (!Exists (candidate))
        {
            outPath = candidate;
            isFree  = true;
            break;
        }
    }

    //  Ninety-nine names taken in one second is not a collision any more, it is
    //  something else going wrong, and inventing a hundredth would not help.
    CBR (isFree);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileOps::IsCopyIntact
//
////////////////////////////////////////////////////////////////////////////////

bool DiskFileOps::IsCopyIntact (const std::string & path, const ImageIdentity & written) const
{
    return !written.recorded || ReadIdentity (path).Matches (written);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileOps::WriteOrUseCopyFolder
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFileOps::WriteOrUseCopyFolder (const std::string & imagePath, const WriteCopyFn & write, std::string & outPath) const
{
    HRESULT          hr      = write (imagePath, outPath);
    HRESULT          hrCopy  = S_OK;
    Win32DiskFileIo  localIo;
    IDiskFileIo    & io      = (fileIo != nullptr) ? *fileIo : localIo;
    std::string      copied;



    if (FAILED (hr) && !copyFolder.empty())
    {
        hrCopy = io.CreateFolder (copyFolder);

        if (SUCCEEDED (hrCopy))
        {
            hrCopy = write (PreservedCopy::GetPathInFolder (copyFolder, imagePath), copied);
        }

        if (SUCCEEDED (hrCopy))
        {
            hr      = S_OK;
            outPath = copied;
        }
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileOps::WriteNewPreservedCopy
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFileOps::WriteNewPreservedCopy (const std::string & imagePath, const std::string & stamp, const std::vector<Byte> & bytes, std::string & outPath) const
{
    return WriteOrUseCopyFolder (imagePath, [&] (const std::string & path, std::string & outCopy) { return WritePreservedCopyAt (path, stamp, bytes, outCopy); }, outPath);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileOps::WritePreservedCopyAt
//
//  Never over a file that is there. The path in outPath can be one reserved
//  for a question, with a file at it by now, and another program can write a
//  file between the check and the write.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFileOps::WritePreservedCopyAt (const std::string & imagePath, const std::string & stamp, const std::vector<Byte> & bytes, std::string & outPath) const
{
    HRESULT  hr      = S_OK;
    int      attempt = 0;
    bool     isDone  = false;
    bool     isTaken = outPath.empty() || Exists (outPath);



    for (attempt = 0; !isDone && attempt < PreservedCopy::kMaxAttempts; attempt++)
    {
        if (isTaken)
        {
            hr = FindFreePreservedPath (imagePath, stamp, outPath);
            CHR (hr);
        }

        hr      = Commit (outPath, bytes, CommitMode::CreateNew);
        isTaken = hr == HRESULT_FROM_WIN32 (ERROR_ALREADY_EXISTS) || hr == HRESULT_FROM_WIN32 (ERROR_FILE_EXISTS);
        isDone  = !isTaken;
    }

    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileOps::CommitWozCopy
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFileOps::CommitWozCopy (const std::string & chosen, const std::vector<Byte> & wozBytes, std::string & outPath) const
{
    HRESULT  hr      = S_OK;
    bool     isTaken = false;



    outPath = fs::path (chosen).replace_extension (".woz").string();

    if (IsSameFile (outPath, chosen))
    {
        hr = Commit (outPath, wozBytes, CommitMode::Replace);
        CHR (hr);
    }
    else
    {
        isTaken = Exists (outPath);

        if (!isTaken)
        {
            hr      = Commit (outPath, wozBytes, CommitMode::CreateNew);
            isTaken = hr == HRESULT_FROM_WIN32 (ERROR_ALREADY_EXISTS) || hr == HRESULT_FROM_WIN32 (ERROR_FILE_EXISTS);
        }

        if (isTaken)
        {
            hr = WriteRecoveryImageAt (chosen, wozBytes, false, outPath);
        }

        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileOps::WriteNewRecoveryImage
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFileOps::WriteNewRecoveryImage (const std::string & imagePath, const std::vector<Byte> & wozBytes, bool isNameFixed, std::string & outPath) const
{
    return WriteOrUseCopyFolder (imagePath, [&] (const std::string & path, std::string & outCopy) { return WriteRecoveryImageAt (path, wozBytes, isNameFixed, outCopy); }, outPath);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileOps::WriteRecoveryImageAt
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskFileOps::WriteRecoveryImageAt (const std::string & imagePath, const std::vector<Byte> & wozBytes, bool isNameFixed, std::string & outPath) const
{
    HRESULT  hr      = S_OK;
    int      attempt = 0;
    bool     isDone  = false;
    bool     isFree  = false;
    bool     isTaken = false;



    for (attempt = 0; !isDone && attempt < BayFileAccess::kMaxRecoveryNameAttempts; attempt++)
    {
        outPath = BayFileAccess::MakeRecoveryPath (imagePath, attempt);
        isFree  = isNameFixed || !Exists (outPath);

        if (isFree)
        {
            hr      = Commit (outPath, wozBytes, CommitMode::CreateNew);
            isTaken = hr == HRESULT_FROM_WIN32 (ERROR_ALREADY_EXISTS) || hr == HRESULT_FROM_WIN32 (ERROR_FILE_EXISTS);
            isDone  = isNameFixed || !isTaken;
        }
    }

    CBREx (isDone, HRESULT_FROM_WIN32 (ERROR_FILE_EXISTS));
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileOps::ProbeWritability
//
//  Prefers the read-only attribute (surfaced via the owner_write perms bit on
//  Windows) so a plain read-only file reports its true cause; otherwise
//  probes with a non-truncating read+write open to catch ACL denials and
//  exclusive locks.
//
////////////////////////////////////////////////////////////////////////////////

void DiskFileOps::ProbeWritability (const std::string & path, bool & outReadOnly, bool & outNoPermission)
{
    std::error_code  ec;
    fs::file_status  st;
    fs::path         p (LongPath::ToWin32 (path));



    outReadOnly     = false;
    outNoPermission = false;

    if (!path.empty() && fs::exists (p, ec))
    {
        st = fs::status (p, ec);

        if (!ec && (st.permissions() & fs::perms::owner_write) == fs::perms::none)
        {
            outReadOnly = true;
        }
        else
        {
            std::fstream  probe (p, std::ios::in | std::ios::out | std::ios::binary);

            outNoPermission = !probe.good();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileOps::IsSameFile
//
//  Whether two paths are one file, after `..` and `.\` are resolved.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskFileOps::IsSameFile (const std::string & left, const std::string & right)
{
    return MountedImageState::IsSamePath (fs::path (left).lexically_normal().string(),
                                          fs::path (right).lexically_normal().string());
}
