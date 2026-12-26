#include "Pch.h"

#include "FakeDiskFileIo.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiskFileIo::FakeDiskFileIo
//
////////////////////////////////////////////////////////////////////////////////

FakeDiskFileIo::FakeDiskFileIo() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiskFileIo::~FakeDiskFileIo
//
////////////////////////////////////////////////////////////////////////////////

FakeDiskFileIo::~FakeDiskFileIo() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiskFileIo::FoldSlashes
//
////////////////////////////////////////////////////////////////////////////////

std::string FakeDiskFileIo::FoldSlashes (std::string path)
{
    std::replace (path.begin(), path.end(), '/', '\\');
    return path;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiskFileIo::SimulatePowerLoss
//
////////////////////////////////////////////////////////////////////////////////

void FakeDiskFileIo::SimulatePowerLoss()
{
    files = durable;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiskFileIo::SeedDurable
//
////////////////////////////////////////////////////////////////////////////////

void FakeDiskFileIo::SeedDurable (const std::string & path, const vector<Byte> & bytes)
{
    files[path]   = bytes;
    durable[path] = bytes;
    stamps[path]  = FileStamp { bytes.size(), 1 };
}





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiskFileIo::ReadAllBytes
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FakeDiskFileIo::ReadAllBytes (const std::string & path, vector<Byte> & outBytes)
{
    auto  found = files.find (path);



    wholeReads++;

    if (failNextRead)
    {
        failNextRead = false;
        return HRESULT_FROM_WIN32 (ERROR_SHARING_VIOLATION);
    }

    if (found == files.end())
    {
        return HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND);
    }

    outBytes = found->second;

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiskFileIo::WriteAllBytes
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FakeDiskFileIo::WriteAllBytes (const std::string & path, const vector<Byte> & bytes)
{
    writeCount++;
    writtenPaths.push_back (path);
    operations.push_back ("Write");
    metadata[path] = Metadata();

    if (failNextWrite || (!failWritesContaining.empty() && path.find (failWritesContaining) != std::string::npos))
    {
        failNextWrite = false;

        files[path]   = vector<Byte> (bytes.begin(), bytes.begin() + (bytes.size() / 2));
        stamps[path]  = FileStamp { files[path].size(), 1 };
        durable[path] = vector<Byte> (files[path].size(), 0);

        return nextWriteError;
    }

    files[path]   = bytes;
    stamps[path]  = FileStamp { bytes.size(), 1 };
    durable[path] = vector<Byte> (bytes.size(), 0);

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiskFileIo::WriteAt
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FakeDiskFileIo::WriteAt (const std::string & path, uint64_t offset, std::span<const Byte> bytes)
{
    auto  found = files.find (path);



    writeCount++;

    if (found == files.end())
    {
        return HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND);
    }

    if (offset + bytes.size() > found->second.size())
    {
        return HRESULT_FROM_WIN32 (ERROR_HANDLE_EOF);
    }

    if (failNextWrite)
    {
        failNextWrite = false;
        return nextWriteError;
    }

    std::copy (bytes.begin(), bytes.end(), found->second.begin() + (ptrdiff_t) offset);

    if (isTimeChangedByWrites)
    {
        stamps[path].modifiedUnix++;
    }

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiskFileIo::ReadAt
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FakeDiskFileIo::ReadAt (const std::string & path, uint64_t offset, std::span<Byte> outBytes)
{
    auto  found = files.find (path);



    if (found == files.end())
    {
        return HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND);
    }

    if (offset + outBytes.size() > found->second.size())
    {
        return HRESULT_FROM_WIN32 (ERROR_HANDLE_EOF);
    }

    if (badOffset.has_value() && *badOffset >= offset && *badOffset < offset + outBytes.size())
    {
        return HRESULT_FROM_WIN32 (ERROR_CRC);
    }

    std::copy_n (found->second.begin() + (ptrdiff_t) offset, outBytes.size(), outBytes.begin());
    bytesReadAt += outBytes.size();
    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiskFileIo::Stat
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FakeDiskFileIo::Stat (const std::string & path, FileStamp & outStamp)
{
    auto  found = stamps.find (path);



    if (found == stamps.end())
    {
        return HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND);
    }

    outStamp = found->second;

    if (mutateStampOnNextStat)
    {
        mutateStampOnNextStat = false;
        outStamp.modifiedUnix++;
    }

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiskFileIo::Exists
//
////////////////////////////////////////////////////////////////////////////////

bool FakeDiskFileIo::Exists (const std::string & path)
{
    return files.find (path) != files.end();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiskFileIo::ListFiles
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FakeDiskFileIo::ListFiles (const std::string & folder, std::vector<std::string> & outNames)
{
    std::string  prefix = FoldSlashes (folder) + "\\";



    outNames.clear();

    for (const auto & [key, bytes] : files)
    {
        std::string  path = FoldSlashes (key);



        if (path.starts_with (prefix) && path.find ('\\', prefix.size()) == std::string::npos)
        {
            outNames.push_back (path.substr (prefix.size()));
        }
    }

    std::sort (outNames.begin(), outNames.end());
    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiskFileIo::ListFolders
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FakeDiskFileIo::ListFolders (const std::string & folder, std::vector<std::string> & outNames)
{
    std::string  prefix = FoldSlashes (folder) + "\\";
    size_t       slash  = 0;



    outNames.clear();

    for (const auto & [key, bytes] : files)
    {
        std::string  path = FoldSlashes (key);



        slash = path.find ('\\', prefix.size());

        if (path.starts_with (prefix) && slash != std::string::npos)
        {
            outNames.push_back (path.substr (prefix.size(), slash - prefix.size()));
        }
    }

    std::sort (outNames.begin(), outNames.end());
    outNames.erase (std::unique (outNames.begin(), outNames.end()), outNames.end());
    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiskFileIo::IsFolder
//
////////////////////////////////////////////////////////////////////////////////

bool FakeDiskFileIo::IsFolder (const std::string & path)
{
    std::string  prefix = FoldSlashes (path) + "\\";



    return std::any_of (files.begin(), files.end(), [&prefix] (const auto & file) { return FoldSlashes (file.first).starts_with (prefix); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiskFileIo::Remove
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FakeDiskFileIo::Remove (const std::string & path)
{
    removeCount++;
    files.erase (path);
    stamps.erase (path);
    durable.erase (path);
    metadata.erase (path);

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiskFileIo::ReplaceAtomically
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FakeDiskFileIo::ReplaceAtomically (const std::string & tempPath, const std::string & targetPath)
{
    auto  found = files.find (tempPath);



    replaceCount++;
    operations.push_back ("Replace");

    if (failNextReplace)
    {
        failNextReplace = false;
        return nextReplaceError;
    }

    if (found == files.end())
    {
        return HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND);
    }

    Move (tempPath, targetPath);

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiskFileIo::FlushToStorage
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FakeDiskFileIo::FlushToStorage (const std::string & path)
{
    flushCount++;
    flushedPaths.push_back (path);
    operations.push_back ("Flush");

    if (failNextFlush)
    {
        failNextFlush = false;
        return HRESULT_FROM_WIN32 (ERROR_IO_DEVICE);
    }

    if (!Exists (path))
    {
        return HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND);
    }

    durable[path] = files[path];

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiskFileIo::SetReadOnly
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FakeDiskFileIo::SetReadOnly (const std::string & path, bool readOnly)
{
    readOnlyFiles[path] = readOnly;
    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiskFileIo::SetHidden
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FakeDiskFileIo::SetHidden (const std::string & path, bool hidden)
{
    hiddenFiles[path] = hidden;
    setHiddenPaths.push_back (path);
    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiskFileIo::CopyFileMetadata
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FakeDiskFileIo::CopyFileMetadata (const std::string & fromPath, const std::string & toPath)
{
    metadataCount++;
    operations.push_back ("CopyMetadata");

    if (failNextMetadata)
    {
        failNextMetadata = false;
        return E_ACCESSDENIED;
    }

    if (!Exists (fromPath) || !Exists (toPath))
    {
        return HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND);
    }

    metadata[toPath]    = metadata[fromPath];
    hiddenFiles[toPath] = hiddenFiles[fromPath];

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiskFileIo::RenameWithoutReplacing
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FakeDiskFileIo::RenameWithoutReplacing (const std::string & tempPath, const std::string & targetPath)
{
    auto  found = files.find (tempPath);



    renameCount++;
    operations.push_back ("Rename");

    if (failNextRename)
    {
        failNextRename = false;
        return HRESULT_FROM_WIN32 (ERROR_ACCESS_DENIED);
    }

    if (Exists (targetPath))
    {
        return HRESULT_FROM_WIN32 (ERROR_ALREADY_EXISTS);
    }

    if (found == files.end())
    {
        return HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND);
    }

    Move (tempPath, targetPath);

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiskFileIo::Move
//
////////////////////////////////////////////////////////////////////////////////

void FakeDiskFileIo::Move (const std::string & tempPath, const std::string & targetPath)
{
    files[targetPath]    = files[tempPath];
    stamps[targetPath]   = FileStamp { files[tempPath].size(), 2 };
    durable[targetPath]  = durable[tempPath];
    metadata[targetPath] = metadata[tempPath];

    hiddenFiles[targetPath] = hiddenFiles[tempPath];

    files.erase (tempPath);
    stamps.erase (tempPath);
    durable.erase (tempPath);
    metadata.erase (tempPath);
    hiddenFiles.erase (tempPath);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiskFileIo::GetWorkingDirectory
//
////////////////////////////////////////////////////////////////////////////////

std::string FakeDiskFileIo::GetWorkingDirectory() const
{
    return workingDirectory;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiskFileIo::IsHeldByAnotherProcess
//
////////////////////////////////////////////////////////////////////////////////

bool FakeDiskFileIo::IsHeldByAnotherProcess (const std::string & path)
{
    UNREFERENCED_PARAMETER (path);

    return reportHeldByOther;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiskFileIo::GetFileSystemId
//
////////////////////////////////////////////////////////////////////////////////

uintptr_t FakeDiskFileIo::GetFileSystemId() const
{
    return reinterpret_cast<uintptr_t> (this);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiskFileIo::WritePayloadToStandardOutput
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FakeDiskFileIo::WritePayloadToStandardOutput (const vector<Byte> & bytes)
{
    standardOutput.insert (standardOutput.end(), bytes.begin(), bytes.end());

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiskFileIo::HasNoTemporaryFiles
//
////////////////////////////////////////////////////////////////////////////////

bool FakeDiskFileIo::HasNoTemporaryFiles() const
{
    for (const auto & entry : files)
    {
        if (entry.first.find (".tmp") != std::string::npos)
        {
            return false;
        }
    }

    return true;
}
