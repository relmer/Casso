#pragma once

#include "Pch.h"

#include "Devices/BlockDevice/IReplayMedia.h"
#include "Devices/Disk/IDiskImage.h"
#include "Devices/Disk/ISavedImageDrive.h"
#include "Shell/FloppyMedium.h"
#include "Shell/MachineRomIdentity.h"

class BlockDeviceMedia;
struct PortConfig;
class Disk2Controller;
class DiskImage;
class DiskImageStore;
class HostFileVersions;
class IDiskFileIo;
class ISavedImageDrive;
class MountDiagnosis;
struct MachineConfig;
struct MachineParts;
struct HardDiskPath;
struct RestoredImage;
struct SavedImageHistory;
enum class RestoredImageFile;
class Sony35Drive;
struct TrackCopy;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMediaProblem
//
//  `drive` is the drive whose image did not attach, and is empty for a problem
//  with the card.
//
////////////////////////////////////////////////////////////////////////////////

struct BlockMediaProblem
{
    struct Drive
    {
        bool  isHardDisk = true;
        int   slot       = 0;
        int   drive      = 0;
    };

    std::wstring          text;
    std::optional<Drive>  drive;
};





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStorage
//
//  A machine's disks outside the 5.25-inch drive bays: its hard disks and
//  3.5-inch drives, how they access their image files, and their copies for
//  a replay on a second machine. And the link from the drive bays to the
//  Disk II cards.
//
////////////////////////////////////////////////////////////////////////////////

class MachineStorage
{
public:
    //  How a file's write protection is found.
    using WriteProtectProbe = std::function<WriteProtectInfo (const std::string & path)>;

    //  A hard disk's image back on its file, by its card's slot and the
    //  drive's SCSI ID (0 for a ProFile), with whether its file reopened.
    using HardDiskReturnListener = std::function<void (int slot, int drive, const std::string & path, HRESULT hr)>;

    MachineStorage (MachineParts & parts, MachineConfig & config, DiskImageStore & diskStore);
    ~MachineStorage();

    MachineStorage (const MachineStorage &)             = delete;
    MachineStorage & operator= (const MachineStorage &) = delete;

    //  How the hard disks and 3.5-inch drives access their image files, and
    //  how a file's write protection is found. Both default to the host's
    //  file system. A test can use an in-memory file system, whose probe
    //  reports every file writable unless the test sets a probe too.
    void                SetBlockMediaFileIo (IDiskFileIo * fileIo, WriteProtectProbe probe = nullptr);
    IDiskFileIo       & GetBlockMediaFileIo ();
    WriteProtectInfo    ProbeBlockMedia     (const std::string & path) const;

    //  Why an image the machine file lists did not attach, and other problems
    //  with a storage card, one line each, for a notice; cleared at each build.
    std::vector<BlockMediaProblem>  & GetBlockMediaProblems() noexcept { return m_blockMediaProblems; }

    //  The problems with a card, and the ones with an image whose drive has no
    //  disk now. A saved state can have put the disk in the drive after the
    //  build.
    std::vector<std::wstring>  GetCardProblems  () const;
    std::vector<std::wstring>  GetImageProblems ();

    //  Where the stock hard disk image is made and found; with none, an
    //  HD20SC that lists "stock" has no image.
    void                 SetStockImageFolder (const std::string & folder) { m_stockImageFolder = folder; }
    const std::string  & GetStockImageFolder () const noexcept            { return m_stockImageFolder; }

    //  The 3.5-inch drive at `drive` of the UniDisk 3.5 or 3.5 controller
    //  card in `slot`, or for slot 0 the //c disk port's: the //c Plus's
    //  internal drive as drive 0, then the drives on the chain. Null for a
    //  slot or drive without one. Inserting or ejecting runs on the CPU
    //  thread.
    Sony35Drive  * FindFloppy35           (int slot, int drive) const;
    HRESULT        EjectFloppy35          (int slot, int drive);
    HRESULT        EjectFloppy35Elsewhere (int slot, int drive, const std::string & path);

    //  Every floppy insert goes through this, for either medium. A 5.25-inch
    //  failure sets outDiagnosis, a 3.5-inch one sets outError.
    HRESULT  InsertFloppy (FloppyMedium medium, int slot, int drive, const std::string & path,
                           MountDiagnosis & outDiagnosis, std::wstring & outError);

    //  The machine config's 3.5-inch disks, inserted at the end of the build.
    void  InsertStartupFloppies();

    //  A hard disk's image, by its card's slot and the drive's SCSI ID (0 for
    //  a ProFile), with the machine build's checks. When an image fails them,
    //  the drive has its image from before. The machine's configuration takes
    //  the new image. Runs on the CPU thread.
    HRESULT  AttachHardDisk (int slot, int drive, const std::string & path, std::wstring & outError);

    //  The file at `path` in a drive whose disk is in memory, in place of that
    //  disk, though the disk has the same path. When the file doesn't go in,
    //  the drive has the disk from before. Runs on the CPU thread.
    HRESULT  ReloadImage    (bool isHardDisk, int slot, int drive, const std::string & path, std::wstring & outError);

    //  Every hard disk and 3.5-inch drive a machine state has the image of,
    //  with its address as AttachHardDisk or FindFloppy35 takes it.
    using ImageDriveVisitor = std::function<void (ISavedImageDrive & drive, bool isHardDisk, int slot, int index)>;

    void                VisitImageDrives (const ImageDriveVisitor & visit);
    ISavedImageDrive  * FindImageDrive   (bool isHardDisk, int slot, int drive);

    //  The machine's MachineConfig::isTemporary.
    bool                IsTemporary      () const;

    //  Whether a state's disk with this path is only in memory. A temporary
    //  machine doesn't open a file that only the state has, so it can't write
    //  to a disk that another Casso has in a drive. SetFilesBeforeLoad saves
    //  the files the drives are on, before a load replaces the disks.
    bool                IsKeptInMemory     (const std::string & path) const;
    void                SetFilesBeforeLoad ();

    //  Each hard disk port's image in the configuration, set to the image in
    //  its drive, after a state from before an image change is loaded.
    void     MatchHardDiskImages ();

    //  The path each hard disk was attached with, where the configuration has
    //  another image: the stock one, or a new file the disk was saved to.
    std::vector<HardDiskPath>  GetHardDiskPaths () const;

    //  Each hard disk whose image is the copy in memory that an image change
    //  replaced, and each 3.5-inch drive whose disk is the copy that an
    //  insert or eject put in memory, back on the image's file, when the
    //  machine goes live there. The return listener is called for each hard
    //  disk, and the image listener for each 3.5-inch disk whose file changed
    //  or didn't open. Runs on the CPU thread.
    void     ReturnImagesToFiles       ();

    //  A state load is replacing the disks in the drives, so
    //  ReturnImagesToFiles only releases the files of the disks in history.
    void     SetReplacingImages        (bool isReplacing) { m_isReplacingImages = isReplacing; }

    void     SetHardDiskReturnListener (HardDiskReturnListener listener) { m_hardDiskReturnListener = std::move (listener); }

    //  Called for a disk whose file another program changed or removed, once
    //  the disk is in memory or in a new file.
    using ImageListener = std::function<void (const RestoredImage & image)>;

    void     SetImageListener          (ImageListener listener) { m_imageListener = std::move (listener); }
    void     ReportImage               (const RestoredImage & image);

    //  A disk that FlushImages couldn't save.
    struct UnsavedImage
    {
        bool         isHardDisk = true;
        int          slot       = 0;
        int          drive      = 0;
        std::string  path;
        bool         isInMemory = false;

        //  For a disk that FlushBeforeHistory couldn't save.
        uint64_t     contentsId = 0;
    };

    //  Writes pending changes to the disks' files, before other disks or
    //  another machine replace them. A disk whose file changed or can't be
    //  written goes to a new file, as does one in memory that `flush`
    //  includes, and is reported. Fails when a disk can't be saved at all, with
    //  every such disk in `outUnsaved`.
    HRESULT  FlushImages               (ImageFlush flush, std::vector<UnsavedImage> & outUnsaved);

    //  Called after each keyframe is taken, with its KeyframeInfo::id.
    void     NoteKeyframe              (uint64_t id);

    //  The same as Casso closes for a debugger client, with no report to the
    //  image listener. Each disk that couldn't be saved to its file is in
    //  outDisks, with the new file it was saved to.
    struct ClosingImage
    {
        bool         isHardDisk = true;
        int          slot       = 0;
        int          drive      = 0;
        std::string  path;
        std::string  newPath;
    };

    void     FlushImagesForClose       (bool isCopyAllowed, std::vector<ClosingImage> & outDisks);

    //  Releases each hard disk image an image change replaced, and each
    //  3.5-inch disk that left its drive, that is in no keyframe with an id
    //  in `ids`: those of every keyframe left in history, in ascending order.
    void     PruneRetainedImages       (std::span<const uint64_t> ids);

    //  History forked where the machine is, and a branch has the hard disks'
    //  writes after here.
    void     ForkImageHistory          ();

    //  The history of the hard disks and 3.5-inch drives for a state file,
    //  with `ids` in the order the file has the keyframes; and the same put
    //  back for the disks a state file loaded, whose `count` keyframes have
    //  ids from `firstId` on. Fails with ERROR_INVALID_DATA when the drives or
    //  the disks in them aren't those, and StopImageHistory then clears what
    //  was put back.
    HRESULT  SaveImageHistory          (std::span<const uint64_t> ids, SavedImageHistory & outImages);
    HRESULT  RestoreImageHistory       (uint64_t firstId, size_t count, const SavedImageHistory & images);

    //  Empties each hard disk's write log and releases each 3.5-inch disk
    //  that left its drive, when recording stops.
    void     StopImageHistory          ();

    //  Before the machine goes back in history: writes each hard disk's and
    //  3.5-inch disk's pending changes to its file, since a replay that fails can't make them again.
    void     FlushBeforeHistory        ();

    //  For a machine that isn't at live and can't be moved there: no disk's
    //  file is written with contents from before the file's. A hard disk or
    //  3.5-inch disk that differs from its file goes to memory, and a 5.25-inch
    //  disk's next flush goes to a new file. True when a disk differs from its
    //  file.
    bool     LeaveNewerFiles           ();

    //  The machine goes on from a point in the past. Reports each disk with
    //  writes after that point that FlushBeforeHistory couldn't save.
    void     ReportWritesCut           ();

    //  The bytes the hard disks' write logs and the 3.5-inch disks that left
    //  their drives add to the history's budget.
    size_t   GetImageHistoryBytes      ();

    //  A hard disk whose image is in memory, because its file didn't reopen,
    //  saved to a new file at `path`, which the configuration then has.
    //  Fails behind live, where the disk is older than its file. Runs on the
    //  CPU thread.
    HRESULT  SaveImageAs     (bool isHardDisk, int slot, int drive, const std::string & path, std::wstring & outError);

    //  SaveImageAs for a machine that is closing, which can't go live. Behind
    //  live it fails only for the disk's file.
    HRESULT  SaveImageAtExit (bool isHardDisk, int slot, int drive, const std::string & path, std::wstring & outError);

    //  History takes a boundary keyframe: a drive's state changed with no
    //  instruction run.
    void     NotifyImageChanged () const;

    //  The Disk II controller for bays (`slot`, 0) and (`slot`, 1): the main
    //  one for slot 6, whichever slot its card is in, and a second card's for
    //  its slot. Null for a slot without one.
    Disk2Controller  * FindDiskController (int slot) const;

    //  The bay of each Disk II card's drives, the main card's first.
    std::vector<int>   GetDiskBays        () const;

    //  Points the drive's controller at the image the disk store has in that
    //  bay, or at the drive's empty disk when the bay is empty. The store's
    //  default bay-change sink; a shell that installs another sink calls this
    //  from it. BindDiskDrives does it for every drive of every card.
    void  ConnectDiskToController (int slot, int drive);
    void  BindDiskDrives          ();

    //  A Disk II card's 16-sector and 13-sector boot ROMs, and the device on
    //  the bus with the card's ROM on a ][ or ][+, null where the //e's MMU
    //  has it. Either ROM is empty when its file isn't installed. Set by the
    //  machine build. ConnectDiskToController swaps the card's ROM to match
    //  its drive 1's disk.
    void  AddDisk2Roms            (int cardSlot, std::vector<Byte> rom16, std::vector<Byte> rom13, class RomDevice * device);
    void  ClearDisk2Roms          ();

    //  The boot ROM pairs added with AddDisk2Roms, for the ROM identity.
    const std::vector<DiskBootRoms>  & GetBootRoms () const { return m_bootRoms; }

    //  The hard disks, ProFiles and 3.5-inch drives, in an order two machines
    //  built from one configuration share. A replay on a second machine
    //  copies the first machine's disks (CopyReplayMedia, on the thread that
    //  runs the machine) and mounts them in the second's matching drives
    //  (MountReplayMedia), except where `mounted` already has that copy.
    //  Copies from a machine with other drives are bad data.
    void     GetReplayMedia   (std::vector<IReplayMedia *> & outDrives);
    HRESULT  CopyReplayMedia  (std::vector<ReplayBlockMedia> & outCopies);
    HRESULT  MountReplayMedia (const std::vector<ReplayBlockMedia> & copies, std::vector<ReplayBlockMedia> & mounted);

private:
    //  The bay of the main Disk II's drives, whichever slot its card is in.
    static constexpr int  kMainBay = 6;

    //  A card's boot ROMs. `slot` is its drives' bay in the disk store.
    //  `bootTrack` is the last track 0 decoded from its drive 1, and
    //  `isBootTrack13` the answer for it.
    struct Disk2Roms
    {
        int                                slot          = 0;
        int                                cardSlot      = 0;
        std::vector<Byte>                  rom16;
        std::vector<Byte>                  rom13;
        class RomDevice                  * device        = nullptr;
        bool                               is13          = false;
        std::shared_ptr<const TrackCopy>   bootTrack;
        bool                               isBootTrack13 = false;
    };

    //  The card's ROM to match the disk in drive 1: the 13-sector ROM for a
    //  13-sector disk, the 16-sector ROM for any other, when both are set.
    void  MatchDisk2Rom (int slot);

    //  ThirteenSectorCodec::IsThirteenSectorBoot, with track 0's answer
    //  cached until its contents change. A state load replaces every track,
    //  so the contents are compared, not the track's generation.
    static bool  IsThirteenSectorBoot (const DiskImage & image, Disk2Roms & roms);

    //  Whether a replay copy is the one a drive has mounted.
    static bool  IsSameReplayMedia (const ReplayBlockMedia & a, const ReplayBlockMedia & b);

    //  Calls `visit` with each hard disk's and ProFile's media, and with its
    //  card's slot and its drive on the card.
    void  VisitHardDisks (const std::function<void (BlockDeviceMedia & media, int slot, int drive)> & visit) const;

    //  Every 3.5-inch drive that FindFloppy35 finds.
    void  VisitFloppies35 (const std::function<void (Sony35Drive & drive, int slot, int index)> & visit);

    //  AttachHardDisk. With `isReload`, a disk in memory with the same path is
    //  replaced too, and is saved to a new file only when the guest wrote to it
    //  since it was on a file.
    HRESULT  ChangeHardDisk (int slot, int drive, const std::string & path, bool isReload, std::wstring & outError);

    void      ReturnFloppies35ToFiles ();
    void      ReportLostWrites        (RestoredImageFile file);
    uint64_t  ComputeContentsId       (const UnsavedImage & disk);

    //  Reports a disk that was saved to a new file.
    void  ReportFailedEject (int slot, int drive, const std::string & path, bool isInMemory);
    void  ReportMovedImage  (bool isHardDisk, int slot, int drive, const std::string & path, const std::string & newPath, ImageMoveReason reason, bool isInDrive);

    static void  MatchImage (const BlockDeviceMedia & media, PortConfig & ioPort);

    MachineParts                      & m_parts;
    MachineConfig                     & m_config;
    DiskImageStore                    & m_diskStore;
    std::unique_ptr<IDiskFileIo>        m_hostBlockFileIo;
    IDiskFileIo                       * m_blockFileIo = nullptr;
    WriteProtectProbe                   m_blockProbe;
    std::vector<BlockMediaProblem>      m_blockMediaProblems;
    std::string                         m_stockImageFolder;
    HardDiskReturnListener              m_hardDiskReturnListener;
    ImageListener                       m_imageListener;

    //  The hard disks and 3.5-inch disks with changes in no file when the
    //  machine last left live.
    std::vector<UnsavedImage>           m_unsavedAtLive;
    std::shared_ptr<HostFileVersions>   m_floppy35Versions;
    std::vector<Disk2Roms>              m_disk2Roms;
    std::vector<DiskBootRoms>           m_bootRoms;

    //  Set while a state load replaces the disks in the drives.
    bool                                m_isReplacingImages = false;
    std::vector<std::string>            m_filesBeforeLoad;
};
