#include "Pch.h"

#include "Seams/Win32ThumbnailFiles.h"
#include "DiskCheck/ThumbnailStore.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Win32ThumbnailFiles::ReadFile
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32ThumbnailFiles::ReadFile (const std::filesystem::path & path, std::vector<Byte> & outBytes) const
{
    HRESULT          hr     = S_OK;
    std::ifstream    in (path, std::ios::binary | std::ios::ate);
    bool             isOpen = in.is_open();
    std::streamoff   size   = 0;
    std::streamsize  read   = 0;



    outBytes.clear();

    CBREx (isOpen, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));

    //  Read in one call; a character iterator costs a call a byte.
    size = (std::streamoff) in.tellg();
    CBR (size >= 0);

    outBytes.resize ((size_t) size);
    in.seekg (0);
    in.read ((char *) outBytes.data(), (std::streamsize) size);
    read = in.gcount();
    CBR (read == (std::streamsize) size);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32ThumbnailFiles::WriteFile
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32ThumbnailFiles::WriteFile (const std::filesystem::path & path, std::span<const Byte> bytes)
{
    HRESULT          hr     = S_OK;
    std::error_code  error;
    std::ofstream    out;
    bool             isGood = false;



    std::filesystem::create_directories (path.parent_path(), error);

    out.open (path, std::ios::binary | std::ios::trunc);
    out.write ((const char *) bytes.data(), (std::streamsize) bytes.size());

    isGood = out.good();
    CBREx (isGood, HRESULT_FROM_WIN32 (ERROR_WRITE_FAULT));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32ThumbnailFiles::WriteStreams
//
//  The PNG and its record into the image file's streams, and the file's
//  times as they were: a write to any stream of a file sets its last write
//  time, by which a backup or a sync would take the image for a changed one.
//  An empty PNG deletes the picture's stream, and an empty record deletes
//  the record's.
//
//  A read-only image, made so that no emulator writes to the disk, has its
//  streams written too: the attribute is cleared for the write and set
//  again after it.
//
//  Nothing is touched on a drive with no streams, and the times are set
//  again only after a stream is written or deleted. A file changed with no
//  stream written would load a folder that Casso Explorer watches again, the
//  thumbnail would be found, and the streams written again without end.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32ThumbnailFiles::WriteStreams (const std::filesystem::path & image, std::span<const Byte> png, const std::string & record)
{
    HRESULT                    hr         = S_OK;
    WIN32_FILE_ATTRIBUTE_DATA  before     = {};
    BOOL                       hasTimes   = ::GetFileAttributesExW (image.c_str(), GetFileExInfoStandard, &before);
    std::wstring               picture    = image.wstring() + ThumbnailStore::kStreamName;
    std::wstring               fields     = image.wstring() + ThumbnailStore::kRecordStreamName;
    HANDLE                     whole      = INVALID_HANDLE_VALUE;
    bool                       isReadOnly = hasTimes && (before.dwFileAttributes & FILE_ATTRIBUTE_READONLY) != 0;
    bool                       hasStreams = HasStreams (image);
    bool                       isCleared  = false;
    bool                       isTouched  = false;



    CBREx (hasTimes, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));
    CBREx (hasStreams, HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED));

    if (isReadOnly)
    {
        isCleared = ::SetFileAttributesW (image.c_str(), before.dwFileAttributes & ~FILE_ATTRIBUTE_READONLY) != FALSE;
        CBREx (isCleared, HRESULT_FROM_WIN32 (::GetLastError()));
    }

    for (const auto & [name, bytes] : { std::pair (picture, png), std::pair (fields, std::span<const Byte> ((const Byte *) record.data(), record.size())) })
    {
        //  A write time of all ones on a handle stops writes through it from
        //  moving the file's write time. Restoring the time afterward isn't
        //  enough alone: another Casso Explorer writing the same image's
        //  streams at the same moment reads the moved time as the original.
        static constexpr FILETIME  s_kKeepTime = { 0xFFFFFFFF, 0xFFFFFFFF };

        HANDLE                 file        = INVALID_HANDLE_VALUE;
        DWORD                  written     = 0;
        BOOL                   isDone      = FALSE;
        bool                   isDelete    = bytes.empty();
        FILE_DISPOSITION_INFO  disposition = { TRUE };

        file = ::CreateFileW (name.c_str(), isDelete ? DELETE : (GENERIC_WRITE | DELETE), FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, isDelete ? OPEN_EXISTING : OPEN_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);

        if (file == INVALID_HANDLE_VALUE && isDelete)
        {
            continue;
        }

        CBREx (file != INVALID_HANDLE_VALUE, HRESULT_FROM_WIN32 (::GetLastError()));

        ::SetFileTime (file, nullptr, nullptr, &s_kKeepTime);
        isTouched = true;

        if (isDelete)
        {
            isDone = ::SetFileInformationByHandle (file, FileDispositionInfo, &disposition, sizeof (disposition));
        }
        else
        {
            isDone = ::WriteFile (file, bytes.data(), (DWORD) bytes.size(), &written, nullptr) && written == (DWORD) bytes.size() && ::SetEndOfFile (file);
        }

        ::CloseHandle (file);

        CBREx (isDone, HRESULT_FROM_WIN32 (ERROR_WRITE_FAULT));
    }

Error:
    if (isTouched)
    {
        whole = ::CreateFileW (image.c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    }

    if (whole != INVALID_HANDLE_VALUE)
    {
        ::SetFileTime (whole, &before.ftCreationTime, &before.ftLastAccessTime, &before.ftLastWriteTime);
        ::CloseHandle (whole);
    }

    if (isCleared)
    {
        ::SetFileAttributesW (image.c_str(), before.dwFileAttributes);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32ThumbnailFiles::HasStreams
//
//  Whether the image's drive has alternate data streams: NTFS and ReFS do,
//  FAT and exFAT don't.
//
////////////////////////////////////////////////////////////////////////////////

bool Win32ThumbnailFiles::HasStreams (const std::filesystem::path & image)
{
    wchar_t  volume[MAX_PATH] = {};
    DWORD    flags            = 0;
    BOOL     isFound          = ::GetVolumePathNameW (image.c_str(), volume, MAX_PATH);



    isFound = isFound && ::GetVolumeInformationW (volume, nullptr, 0, nullptr, nullptr, &flags, nullptr, 0);

    return isFound && (flags & FILE_NAMED_STREAMS) != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32ThumbnailFiles::RemoveFile
//
////////////////////////////////////////////////////////////////////////////////

void Win32ThumbnailFiles::RemoveFile (const std::filesystem::path & path)
{
    std::error_code  error;



    std::filesystem::remove (path, error);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32ThumbnailFiles::ListFiles
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::filesystem::path> Win32ThumbnailFiles::ListFiles (const std::filesystem::path & folder) const
{
    std::vector<std::filesystem::path>  files;
    std::error_code                     error;



    for (const std::filesystem::directory_entry & entry : std::filesystem::directory_iterator (folder, error))
    {
        files.push_back (entry.path());
    }

    return files;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32ThumbnailFiles::GetStamp
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Win32ThumbnailFiles::GetStamp (const std::filesystem::path & image, uint64_t & outSize, int64_t & outTime) const
{
    HRESULT                    hr      = S_OK;
    WIN32_FILE_ATTRIBUTE_DATA  data    = {};
    BOOL                       hasData = ::GetFileAttributesExW (image.c_str(), GetFileExInfoStandard, &data);



    outSize = ((uint64_t) data.nFileSizeHigh << 32) | data.nFileSizeLow;
    outTime = (int64_t) (((uint64_t) data.ftLastWriteTime.dwHighDateTime << 32) | data.ftLastWriteTime.dwLowDateTime);

    CBREx (hasData, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32ThumbnailFiles::TryGetSize
//
////////////////////////////////////////////////////////////////////////////////

bool Win32ThumbnailFiles::TryGetSize (const std::filesystem::path & file, uint64_t & outSize) const
{
    std::error_code  failed;



    outSize = std::filesystem::file_size (file, failed);

    return !failed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32ThumbnailFiles::GetWriteTime
//
//  In the units of FolderThumbnails::ImageFile's time, as an image queued by
//  a folder sweep and one queued by a list are matched by it.
//
////////////////////////////////////////////////////////////////////////////////

int64_t Win32ThumbnailFiles::GetWriteTime (const std::filesystem::path & file) const
{
    std::error_code  failed;



    return (int64_t) std::filesystem::last_write_time (file, failed).time_since_epoch().count();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32ThumbnailFiles::TryListTree
//
////////////////////////////////////////////////////////////////////////////////

bool Win32ThumbnailFiles::TryListTree (const std::filesystem::path & folder, std::vector<std::filesystem::path> & outFiles) const
{
    std::error_code  error;
    bool             isFolder = std::filesystem::is_directory (folder, error);



    outFiles.clear();

    if (!isFolder)
    {
        return false;
    }

    for (const std::filesystem::directory_entry & entry : std::filesystem::recursive_directory_iterator (folder, std::filesystem::directory_options::skip_permission_denied, error))
    {
        if (entry.is_regular_file (error))
        {
            outFiles.push_back (entry.path());
        }
    }

    return true;
}
