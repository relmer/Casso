#pragma once

#include "Pch.h"

#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/IDiskFileIo.h"
#include "Devices/Disk/IDiskImage.h"
#include "Devices/Disk/ImageIdentity.h"
#include "Devices/Floppy35/ISony35Disk.h"

struct PackedImage;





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

    //  A disk from a machine state, in memory. `content` is its WOZ file.
    HRESULT  MountSaved (const SavedImage & saved, const std::vector<Byte> & content);

    int                  GetSides         () const override { return m_sides; }
    bool                 IsWriteProtected () const override { return m_isProtected; }
    bool                 IsWoz            () const override { return true; }
    const std::string  & GetPath          () const override { return m_path; }
    DiskImage          * GetWozImage      () override       { return &m_image; }

    void     ReadTrack     (int track, int side, std::vector<Byte> & outBits) override;
    HRESULT  Flush         (const Tracks & tracks, std::set<int> & dirty, bool isFileWritten) override;
    HRESULT  Detach        () override { return S_OK; }
    void     Release       () override {}
    HRESULT  SaveState     (StateWriter & writer) const override;
    HRESULT  LoadState     (StateReader & reader) override;
    HRESULT  CopyForReplay (ReplayBlockMedia & outCopy) override;
    bool     IsInMemory    () const override { return m_fileIo == nullptr; }

    //  The file is written only when its tracks differ from the disk's.
    HRESULT  ReturnToFile  (IDiskFileIo & fileIo, bool isFileChanged) override;

    HRESULT                           SaveToNewFile    (IDiskFileIo & fileIo, const std::string & path) override;
    const std::vector<std::string>  & GetFormerPaths   () const override { return m_formerPaths; }
    void                              SetFormerPaths   (const std::vector<std::string> & paths) override { m_formerPaths = paths; }
    HRESULT                           MoveToMemory     (IDiskFileIo & fileIo) override;
    bool                              HasPendingWrites () const override { return m_hasUnwrittenTracks; }
    bool                              HasChangedOnHost () override;

    HRESULT  SaveImage         (SavedImage & outImage) override;
    HRESULT  ReturnSavedToFile (IDiskFileIo & fileIo, const WriteProtectInfo & hostProtect, bool hasUnflushedWrites) override;

private:
    static bool  IsSameTracks (const DiskImage & a, const DiskImage & b);

    //  Whether the disk's tracks are the file's, as last read or written.
    bool         IsSameAsFile () const;

    //  The file's size and time, for HasChangedOnHost, after a read or write.
    void         NoteStamp    ();

    //  The file as last read or written is `bytes` from now on.
    void         SetBytes     (std::vector<Byte> bytes);

    DiskImage                                   m_image;
    std::shared_ptr<const std::vector<Byte>>    m_bytes;
    std::shared_ptr<const PackedImage>          m_packed;   // m_bytes, packed by the last save
    IDiskFileIo                               * m_fileIo             = nullptr;
    std::string                                 m_path;
    std::vector<std::string>                    m_formerPaths;
    FileStamp                                   m_stamp;
    ImageIdentity                               m_savedIdentity;   // the file's at the save, for a disk from a state
    bool                                        m_hasUnwrittenTracks = false;
    bool                                        m_isFromState        = false;    // a state was loaded since the last flush to the file
    bool                                        m_isProtected        = false;
    int                                         m_sides              = 2;
};
