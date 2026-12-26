#pragma once

#include "Pch.h"

#include "Devices/Disk/IDiskFileIo.h"





////////////////////////////////////////////////////////////////////////////////
//
//  HostFileVersions
//
//  The files the 3.5-inch drives have opened, each with a version: a number
//  that goes up when something other than Casso changes the file. A disk that
//  left its drive has the version its file had. When the disk goes back to the
//  file, the same version means that every write to the file since then was
//  Casso's.
//
//  One is shared by every drive of a machine, since a disk can move from one
//  drive to another. A change is found by comparing the size and time of the
//  file with those from the last time Casso opened or released it.
//
////////////////////////////////////////////////////////////////////////////////

class HostFileVersions
{
public:
    //  The file's version, now that a drive has it open.
    uint64_t  Open      (IDiskFileIo & fileIo, const std::string & path);

    //  A drive released the file. `hasChanged` is whether another program
    //  changed it while the drive had it.
    void      Close     (IDiskFileIo & fileIo, const std::string & path, bool hasChanged);

    //  A drive released the file, which can have the contents of another disk
    //  from now on, so no earlier version is current.
    void      Leave     (IDiskFileIo & fileIo, const std::string & path, bool hasChanged);

    bool      IsCurrent (IDiskFileIo & fileIo, const std::string & path, uint64_t version);

    //  Whether another program changed the file after `version`.
    bool      IsChangedSince (IDiskFileIo & fileIo, const std::string & path, uint64_t version);

    //  Whether the file changed or went since Casso last opened or released it.
    bool      IsChanged (IDiskFileIo & fileIo, const std::string & path) const;

private:
    struct File
    {
        FileStamp  stamp;
        uint64_t   version        = 0;
        uint64_t   outsideVersion = 0;   // the last one that another program made
    };

    //  The path of the file on the host, for an image inside another file too,
    //  without regard to case.
    static std::string  GetHostPath (const std::string & path);
    static FileStamp    ReadStamp   (IDiskFileIo & fileIo, const std::string & path);

    std::map<std::string, File>  m_files;
};
