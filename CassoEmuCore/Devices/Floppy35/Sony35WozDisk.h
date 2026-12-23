#pragma once

#include "Pch.h"

#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/IDiskFileIo.h"
#include "Devices/Disk/IDiskImage.h"
#include "Devices/Floppy35/ISony35Disk.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35WozDisk
//
//  A WOZ 2 image of a 3.5-inch disk. A track's bits are the WOZ track at TMAP
//  entry track * 2 + side, and Flush writes the written tracks back into the
//  WOZ file. A replay's copy has no file and writes nothing.
//
////////////////////////////////////////////////////////////////////////////////

class Sony35WozDisk : public ISony35Disk
{
public:
    //  Write protected when INFO marks it or the host file is read only.
    //  `fileIo` is null for a replay's copy.
    HRESULT  Load (IDiskFileIo * fileIo, const std::string & path, const std::vector<Byte> & bytes, const WriteProtectInfo & hostProtect, std::wstring & outError);

    int                  GetSides         () const override { return m_sides; }
    bool                 IsWriteProtected () const override { return m_isProtected; }
    bool                 IsWoz            () const override { return true; }
    const std::string  & GetPath          () const override { return m_path; }
    DiskImage          * GetWozImage      () override       { return &m_image; }

    void     ReadTrack     (int track, int side, std::vector<Byte> & outBits) override;
    HRESULT  Flush         (const Tracks & tracks, std::set<int> & dirty) override;
    HRESULT  Detach        () override { return S_OK; }
    HRESULT  SaveState     (StateWriter & writer) const override;
    HRESULT  LoadState     (StateReader & reader) override;
    HRESULT  CopyForReplay (ReplayBlockMedia & outCopy) override;
    bool     IsInMemory    () const override { return m_fileIo == nullptr; }

    //  The file is written only when its tracks differ from the disk's.
    HRESULT  ReturnToFile  (IDiskFileIo & fileIo, bool isFileChanged) override;

    HRESULT  SaveToNewFile    (IDiskFileIo & fileIo, const std::string & path) override;
    bool     HasChangedOnHost () override;

    //  The paths a copy's image had before SaveToNewFile.
    void     SetFormerPaths   (const std::vector<std::string> & paths) { m_formerPaths = paths; }

private:
    static bool  IsSameTracks (const DiskImage & a, const DiskImage & b);

    //  The file's size and time, for HasChangedOnHost, after a read or write.
    void         NoteStamp    ();

    DiskImage                                 m_image;
    std::shared_ptr<const std::vector<Byte>>  m_bytes;
    IDiskFileIo                             * m_fileIo      = nullptr;
    std::string                               m_path;
    std::vector<std::string>                  m_formerPaths;
    FileStamp                                 m_stamp;
    bool                                      m_isProtected = false;
    int                                       m_sides       = 2;
};
