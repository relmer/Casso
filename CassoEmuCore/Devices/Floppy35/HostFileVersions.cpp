#include "Pch.h"

#include "Devices/Floppy35/HostFileVersions.h"

#include "Devices/Disk/Archives/ContainerPath.h"





////////////////////////////////////////////////////////////////////////////////
//
//  HostFileVersions::Open
//
////////////////////////////////////////////////////////////////////////////////

uint64_t HostFileVersions::Open (IDiskFileIo & fileIo, const std::string & path)
{
    FileStamp    now   = ReadStamp (fileIo, path);
    File       & file  = m_files[GetHostPath (path)];
    bool         isNew = file.version == 0;



    if (isNew || file.stamp.sizeBytes != now.sizeBytes || file.stamp.modifiedUnix != now.modifiedUnix)
    {
        file.version++;
        file.stamp          = now;
        file.outsideVersion = isNew ? 0 : file.version;
    }

    return file.version;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HostFileVersions::Close
//
////////////////////////////////////////////////////////////////////////////////

void HostFileVersions::Close (IDiskFileIo & fileIo, const std::string & path, bool hasChanged)
{
    File  & file = m_files[GetHostPath (path)];



    file.stamp = ReadStamp (fileIo, path);

    if (hasChanged)
    {
        file.version++;
        file.outsideVersion = file.version;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HostFileVersions::Leave
//
////////////////////////////////////////////////////////////////////////////////

void HostFileVersions::Leave (IDiskFileIo & fileIo, const std::string & path, bool hasChanged)
{
    Close (fileIo, path, hasChanged);

    if (!hasChanged)
    {
        m_files[GetHostPath (path)].version++;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HostFileVersions::IsCurrent
//
////////////////////////////////////////////////////////////////////////////////

bool HostFileVersions::IsCurrent (IDiskFileIo & fileIo, const std::string & path, uint64_t version)
{
    return Open (fileIo, path) == version;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HostFileVersions::IsChangedSince
//
////////////////////////////////////////////////////////////////////////////////

bool HostFileVersions::IsChangedSince (IDiskFileIo & fileIo, const std::string & path, uint64_t version)
{
    (void) Open (fileIo, path);

    return m_files[GetHostPath (path)].outsideVersion > version;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HostFileVersions::IsChanged
//
////////////////////////////////////////////////////////////////////////////////

bool HostFileVersions::IsChanged (IDiskFileIo & fileIo, const std::string & path) const
{
    FileStamp  now   = ReadStamp (fileIo, path);
    auto       found = m_files.find (GetHostPath (path));



    return found != m_files.end() && (found->second.stamp.sizeBytes != now.sizeBytes || found->second.stamp.modifiedUnix != now.modifiedUnix);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HostFileVersions::GetHostPath
//
////////////////////////////////////////////////////////////////////////////////

std::string HostFileVersions::GetHostPath (const std::string & path)
{
    std::string  host = path.substr (0, path.find (ContainerPath::kPathSeparator));



    std::transform (host.begin(), host.end(), host.begin(), [] (char c) { return (c == '/') ? '\\' : (char) std::tolower ((unsigned char) c); });

    return host;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HostFileVersions::ReadStamp
//
//  A file that is gone has a stamp of zeros.
//
////////////////////////////////////////////////////////////////////////////////

FileStamp HostFileVersions::ReadStamp (IDiskFileIo & fileIo, const std::string & path)
{
    FileStamp  stamp;
    HRESULT    hr    = fileIo.Stat (path.substr (0, path.find (ContainerPath::kPathSeparator)), stamp);



    if (FAILED (hr))
    {
        stamp = {};
    }

    return stamp;
}





