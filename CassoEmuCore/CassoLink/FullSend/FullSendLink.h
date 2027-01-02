#pragma once

#include "Pch.h"

#include "CassoLink/FullSend/FullSendScreen.h"
#include "CassoLink/Session/CassoLinkSessionTypes.h"
#include "Machines/Apple2/Common/TrackLayoutWriter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendReadReport
//
//  What a disk's read found: the sectors that weren't clean, how many of its
//  tracks were verified, and each track's layout when the link measures.
//
////////////////////////////////////////////////////////////////////////////////

struct FullSendReadReport
{
    std::vector<SectorMark>   marks;
    int                       tracksVerified = 0;
    int                       emptyTracks    = 0;   // tracks where no sector was found
    std::vector<TrackLayout>  layouts;              // each track's, from track 0, or empty
};





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDrive
//
//  A drive in a Full Send's round: drive 1 or 2, a Disk II drive, or from
//  kFirstBlockDrive a 3.5-inch drive the block module lists, by its slot
//  and unit. A 3.5-inch drive is read in 512-byte blocks.
//
////////////////////////////////////////////////////////////////////////////////

struct FullSendDrive
{
    static constexpr int       kFirstBlockDrive = 3;
    static constexpr int       kMaxDrives       = 8;
    static constexpr uint32_t  kBlockBytes      = 512;
    static constexpr int       kBootBlocks      = 6;    // the boot blocks and the directory, for the fingerprint

    //  ProDOS's error for a drive with no disk.
    static constexpr Byte      kNoDisk          = 0x2F;

    int       number = 0;
    Byte      slot   = 0;
    Byte      unit   = 0;
    uint32_t  blocks = 0;

    bool         IsBlock  () const { return number >= kFirstBlockDrive; }
    std::string  GetLabel () const { return std::format ("D{}", number); }

    static bool  IsBlockDrive (int drive) { return drive >= kFirstBlockDrive; }
};

static_assert (FullSendDrive::kMaxDrives == (int) FullSendScreen::kDrives);





////////////////////////////////////////////////////////////////////////////////
//
//  IFullSendLink
//
//  The Apple, as a Full Send uses it. An image is DOS logical sectors in an
//  image-sized buffer. kQuit from any call is Q on the Apple;
//  ERROR_CANCELLED is Cancel on the PC.
//
////////////////////////////////////////////////////////////////////////////////

enum class FullSendKey
{
    Space,
    Quit,
    Drive1,
    Drive2,
    Verify,
    Prefix,
    RawDrive1,      // a raw capture of the drive's disk, started on the PC
    RawDrive2,
    Drive3,         // the drives from FullSendDrive::kFirstBlockDrive, in order
    Drive4,
    Drive5,
    Drive6,
    Drive7,
    Drive8,
};

class IFullSendLink
{
public:
    //  HRESULT_FROM_WIN32 (ERROR_OPERATION_ABORTED).
    static constexpr HRESULT  kQuit = (HRESULT) 0x800703E3;

    virtual ~IFullSendLink () = default;

    virtual bool     HasDrive   (int drive) = 0;

    //  A track's sectors into the image; outHasDisk is clear for a drive with
    //  no readable disk, and outWhole for a track with an unreadable sector.
    virtual HRESULT  ReadTrack  (int drive, int track, std::vector<Byte> & ioImage, bool & outHasDisk, bool & outWhole) = 0;

    //  Every track but those already in the image; an unreadable sector is left
    //  as zeros and listed by track and DOS 3.3 sector.
    virtual HRESULT  ReadDisk   (int drive, std::vector<Byte> & ioImage, std::span<const int> haveTracks, std::vector<std::pair<int, int>> & outUnreadable, FullSendReadReport & outReport) = 0;
    virtual HRESULT  ShowScreen (const FullSendScreen & screen) = 0;

    //  A 13-sector disk's sectors as a .d13 buffer, by the 13-sector module.
    //  outIsComplete is set only when every sector of every track read with a
    //  good checksum or with no data field; otherwise outSectors is empty.
    //  outBlanks has a bit set for each sector with no data field, a word
    //  for each track.
    virtual HRESULT  ReadThirteenDisk (int drive, std::vector<Byte> & outSectors, std::vector<Word> & outBlanks, bool & outIsComplete)
    {
        UNREFERENCED_PARAMETER (drive);
        outSectors.clear();
        outBlanks.clear();
        outIsComplete = false;
        return S_OK;
    }

    //  Whether ReadDisk measures each track's layout, for a WOZ built to the
    //  disk's layout.
    virtual void     SetMeasuring (bool measuring) { UNREFERENCED_PARAMETER (measuring); }

    //  The layouts of a drive's first `tracks` tracks, measured apart from a
    //  read; empty from a link that doesn't measure.
    virtual HRESULT  MeasureLayouts (int drive, int tracks, std::vector<TrackLayout> & outLayouts)
    {
        UNREFERENCED_PARAMETER (drive);
        UNREFERENCED_PARAMETER (tracks);
        outLayouts.clear();
        return S_OK;
    }

    //  No drive turns until a key arrives. The lines are drawn on the Apple until
    //  then.
    virtual HRESULT  WaitForKey (const std::vector<std::string> & lines, FullSendKey & outKey) = 0;

    //  As WaitForKey, with any key's code, as the Apple's keyboard sends it, for
    //  a line typed there.
    virtual HRESULT  WaitForAnyKey (const std::vector<std::string> & lines, Byte & outCode) = 0;

    //  Whether verified reads are on; V on the Apple switches them.
    virtual bool     IsVerifying    () = 0;
    virtual void     ToggleVerify   () = 0;

    //  Whether this PC bootstrapped the Apple, so no CassoLink disk was booted.
    virtual bool     IsBootstrapped () = 0;

    //  A drive's disk captured raw as a WOZ. outReads has every read of the
    //  capture, as CassoLinkCapture::SerializeReads writes them, when reads
    //  are saved, and is empty otherwise. With withEarlier, the WOZ is built
    //  from this capture's reads and those of the drive's capture before it,
    //  which was of the same disk.
    virtual HRESULT  CaptureRaw     (int drive, bool withEarlier, std::vector<Byte> & outWoz, std::vector<Byte> & outReads, std::string & outMarks) = 0;

    //  One raw read of a drive's track 0, for a drive whose track 0 has no
    //  sectors: a revolution that repeats when a disk is in it, and empty
    //  for an empty drive. outSame is set when it is the revolution
    //  `previous` came from (CassoLinkCapture::ProbeRevolution).
    virtual HRESULT  ProbeRaw       (int drive, const std::vector<Byte> & previous, std::vector<Byte> & outRevolution, bool & outSame)
    {
        UNREFERENCED_PARAMETER (drive);
        UNREFERENCED_PARAMETER (previous);
        outRevolution.clear();
        outSame = false;
        return S_OK;
    }

    //  An image the session wrote, by its path, for the boot check. True
    //  when the image is booted, and AwaitBoot then returns once its result
    //  is in the session's status, or after a time limit.
    virtual bool     NoteImage      (const std::string & path) { UNREFERENCED_PARAMETER (path); return false; }
    virtual HRESULT  AwaitBoot      (const std::string & file) { UNREFERENCED_PARAMETER (file); return S_OK; }

    //  Whether the Apple sounds a tone for an image's boot result.
    virtual bool     HasBootTones   () { return false; }

    //  Whether the disk in a drive was write-protected when it was last read.
    virtual bool     IsWriteProtected (int drive) { UNREFERENCED_PARAMETER (drive); return false; }

    //  The Apple's model, as Apple //c; empty when it isn't known.
    virtual std::string  GetModelName () { return std::string(); }

    //  The 3.5-inch drives, numbered from FullSendDrive::kFirstBlockDrive:
    //  the block devices of SmartPort type $01 with 400K or 800K.
    virtual std::vector<FullSendDrive>  GetBlockDrives () { return {}; }

    //  A 3.5-inch drive's blocks, count of them from first. outError is the
    //  device's error, 0 for none and FullSendDrive::kNoDisk for no disk; the
    //  HRESULT is the link's.
    virtual HRESULT  ReadBlocks (int drive, uint32_t first, uint32_t count, std::vector<Byte> & outData, Byte & outError)
    {
        UNREFERENCED_PARAMETER (drive);
        UNREFERENCED_PARAMETER (first);
        UNREFERENCED_PARAMETER (count);
        outData.clear();
        outError = FullSendDrive::kNoDisk;
        return S_OK;
    }

    //  The blocks of a disk's read done before the next ReadBlocks, and in
    //  all, for the progress on the drive's row. A read has no progress
    //  there with a total of 0.
    virtual void     SetBlockProgress (uint32_t done, uint32_t total)
    {
        UNREFERENCED_PARAMETER (done);
        UNREFERENCED_PARAMETER (total);
    }

    //  Whether a 3.5-inch drive has a disk, by its SmartPort STATUS. True
    //  when the drive's STATUS has no disk-in-drive bit, and then a read that
    //  fails with FullSendDrive::kNoDisk is an empty drive.
    virtual HRESULT  HasBlockDisk (int drive, bool & outHasDisk) { UNREFERENCED_PARAMETER (drive); outHasDisk = true; return S_OK; }

    //  A 3.5-inch drive's blocks for the disk in it now, which may differ from
    //  the disk's in it when the Full Send started; 0 when unknown, and then
    //  the drive's listed blocks are used.
    virtual HRESULT  GetBlockCount (int drive, uint32_t & outBlocks) { UNREFERENCED_PARAMETER (drive); outBlocks = 0; return S_OK; }

    //  A 3.5-inch drive's disk ejected, by a SmartPort CONTROL eject. The
    //  drive's error is ignored; the HRESULT is the link's.
    virtual HRESULT  EjectDisk (int drive) { UNREFERENCED_PARAMETER (drive); return S_OK; }

    //  As WaitForKey, which also ends when one of the 3.5-inch drives has a
    //  disk: outDrive is its number, or 0 for a key.
    virtual HRESULT  WaitForDiskOrKey (const std::vector<int> & drives, const std::vector<std::string> & lines, FullSendKey & outKey, int & outDrive)
    {
        UNREFERENCED_PARAMETER (drives);
        outDrive = 0;
        return WaitForKey (lines, outKey);
    }

    //  A line for the activity log.
    virtual void     Report     (const std::string & text) = 0;
};
