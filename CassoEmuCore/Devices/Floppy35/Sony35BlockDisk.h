#pragma once

#include "Pch.h"

#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/Floppy35/ISony35Disk.h"

class IDiskFileIo;





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35BlockDisk
//
//  A block image of 800K, two-sided, or 400K, one-sided. A track is built
//  from its blocks the first time the head is on it, and a written track is
//  decoded back to its blocks on Flush.
//
////////////////////////////////////////////////////////////////////////////////

class Sony35BlockDisk : public ISony35Disk
{
public:
    static constexpr int  kSides = 2;

    //  History doesn't prune a 3.5-inch disk's write log, and a disk that is
    //  ejected and inserted again has a new one, so its keyframes have its
    //  written blocks, 800K at most.
    Sony35BlockDisk() { m_media.SetWholeInKeyframes(); }

    //  Any size other than 800K or 400K fails, with the drive left empty.
    HRESULT  Attach          (IDiskFileIo & fileIo, const std::string & path, const WriteProtectInfo & hostProtect, std::wstring & outError);
    HRESULT  MountReplayCopy (const ReplayBlockMedia & copy);
    HRESULT  MountSaved      (const SavedImage & saved, std::shared_ptr<const std::vector<Byte>> content);

    int                  GetSides         () const override { return m_sides; }
    bool                 IsWriteProtected () const override { return m_media.IsWriteProtected(); }
    bool                 IsWoz            () const override { return false; }
    const std::string  & GetPath          () const override { return m_media.GetPath(); }
    DiskImage          * GetWozImage      () override       { return nullptr; }

    void     ReadTrack     (int track, int side, std::vector<Byte> & outBits) override;
    HRESULT  Flush         (const Tracks & tracks, std::set<int> & dirty, bool isHeld = false) override;
    HRESULT  Detach        () override { return m_media.Detach(); }
    void     Release       () override { m_media.Release(); }
    HRESULT  SaveState     (StateWriter & writer) const override;
    HRESULT  LoadState     (StateReader & reader) override { return m_media.LoadState (reader); }
    HRESULT  CopyForReplay (ReplayBlockMedia & outCopy) override { return m_media.CopyForReplay (outCopy); }
    bool     IsInMemory    () const override { return m_isInMemory; }
    HRESULT  ReturnToFile  (IDiskFileIo & fileIo, bool isFileChanged) override;

    //  A ProDOS-order file, whatever the first one's format was.
    HRESULT                           SaveToNewFile    (IDiskFileIo & fileIo, const std::string & path) override;
    const std::vector<std::string>  & GetFormerPaths   () const override { return m_media.GetFormerPaths(); }
    void                              SetFormerPaths   (const std::vector<std::string> & paths) override { m_media.SetFormerPaths (paths); }
    HRESULT                           MoveToMemory     (IDiskFileIo & fileIo) override;
    void                              ForgetFile       () override { m_media.ForgetFile(); }
    void                              UseFile          (const std::string & path) override { m_media.UseFile (path); }
    bool                              HasPendingWrites () const override { return m_media.HasPendingWrites(); }
    bool                              HasChangedOnHost () override { return m_media.HasChangedOnHost(); }

    HRESULT  SaveImage         (SavedImage & outImage) override;
    HRESULT  ReturnSavedToFile (IDiskFileIo & fileIo, const WriteProtectInfo & hostProtect, bool hasUnflushedWrites) override;

private:
    BlockDeviceMedia  m_media;
    int               m_sides      = kSides;
    bool              m_isInMemory = false;
};
