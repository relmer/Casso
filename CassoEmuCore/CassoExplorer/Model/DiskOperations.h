#pragma once

#include "Pch.h"

#include "CommandLineOptions.h"
#include "Devices/Disk/DiskCommandResult.h"
#include "Devices/Disk/DiskImageSession.h"
#include "Devices/Disk/FilePath.h"
#include "Devices/Disk/IBlockStore.h"
#include "Machines/Apple2/Common/IVolume.h"
#include "Machines/Apple2/Common/SectorReadObserver.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "Machines/Apple2/Common/VolumeTypes.h"

class BlockBuffer;
class FilesystemChoices;
class IDiskFileIo;
class IIntentChannel;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskOperations
//
//  Every verb the command-line disk tool offers, as calls a window can make.
//
//  BYTE IDENTITY BY CONSTRUCTION. Each verb the command line has is answered by
//  building the same options the parser would and calling the same runner, so
//  a put from the window and a put from a script produce one image because
//  they are one code path. The verbs the command line does not have -- a raw
//  read for a preview, a raw write for a copy between two disks, a rename --
//  go through the session and the volume the runner itself uses.
//
//  Every result holds the runner's own diagnostics, so the dialog a user
//  sees quotes the sentence a script's log would show.
//
////////////////////////////////////////////////////////////////////////////////

class DiskOperations
{
public:
    using Encoding  = CommandLineOptions::DiskOptions::Encoding;
    using Numbering = CommandLineOptions::DiskOptions::Numbering;
    using Command   = CommandLineOptions::DiskOptions::Command;

    //  What one operation produced: whether anything was done, and the text
    //  the runner wrote about it.
    struct Result
    {
        HRESULT            hr         = S_OK;
        int                exitStatus = DiskCommandResult::kClean;
        std::string        message;       // diagnostics, warnings included
        std::string        output;        // the runner's stdout text
        std::vector<Byte>  payload;       // a get's bytes when no file was written

        //  A get's resource fork and Finder information, for a file that has one.
        std::vector<Byte>  resourceFork;
        std::vector<Byte>  finderInfo;
        bool               hasResourceFork = false;

        //  For a Read, the sectors of the file the image could not be decoded
        //  at, which read as zeros; for a List, whether the catalog chain was
        //  damaged, so entries may be missing.
        int                unreadSectors  = 0;
        bool               listingDamaged = false;

        bool  Succeeded () const { return SUCCEEDED (hr); }
    };

    //  What a new disk is asked to be, in the command line's own words.
    struct NewDiskRequest
    {
        std::string  containerType;    // dsk, do, po, woz, nib, nb2; empty takes the extension
        std::string  sizeName;         // 140k, 800k, 5m, 10m, 20m, 32m; empty is 140K
        std::string  formatName;       // dos33, prodos, none
        std::string  volumeName;       // a DOS number or a ProDOS name; empty takes the default
        bool         bootable     = false;
        std::string  bootableFrom;     // an operating-system image, when not the stock master
    };

    //  An image opened for listing: a large block image's store, or any other
    //  image's sectors and file bytes, and the volume over them.
    struct ListingVolume
    {
        std::unique_ptr<IBlockStore>   store;
        DiskImageSession::OpenedImage  opened;
        std::unique_ptr<IVolume>       volume;
        VolumeKind                     kind = VolumeKind::Unknown;

        ListingVolume () = default;
        ListingVolume (const ListingVolume &) = delete;
        ListingVolume & operator= (const ListingVolume &) = delete;
    };

    //  No catalog index: the entry is found by its name alone.
    static constexpr size_t  kNoIndex = SIZE_MAX;

    explicit DiskOperations (IDiskFileIo & fileIo);

    void  SetIntentChannel (IIntentChannel * channel) { m_intentChannel = channel; }

    //  The file systems chosen for images detection doesn't recognize.
    void  SetFilesystemChoices (const FilesystemChoices * choices) { m_choices = choices; }

    bool  IsUnrecognized (const std::string & imagePath);

    //  Whether the user chose to read the image as CP/M.
    bool  IsReadAsCpmByChoice (const std::string & imagePath) const { return GetChoice (imagePath) == VolumeKind::Cpm; }

    IDiskFileIo &  GetFileIo () { return m_fileIo; }

    //  For a pass over every file of one image: a large block image stays open
    //  for List and Read while the file's size and time match, so its catalog
    //  is read once.
    void  KeepImageOpen () { m_isImageKept = true; }

    //  Reads through the volume layer.
    Result  List (const std::string & imagePath, VolumeListing & outListing, VolumeKind & outKind) { return List (imagePath, std::string(), outListing, outKind); }

    //  One directory's entries, by path from the volume directory, with the
    //  volume's name and free space.
    Result  List (const std::string & imagePath, const std::string & directory, VolumeListing & outListing, VolumeKind & outKind);

    Result  OpenForListing (const std::string & imagePath, ListingVolume & outVolume);
    //  A catalog index, when given, selects the entry when several entries
    //  share its name, which DOS 3.3 allows.
    Result  Read (const std::string & imagePath, const std::string & name, FilePayload & outPayload, size_t catalogIndex = kNoIndex);

    //  The image's sectors as every volume reads them: a 140K disk in DOS
    //  order, any other in block order.
    Result  ReadSectors (const std::string & imagePath, std::vector<Byte> & outSectors);

    //  The same for a disk with or without a file system.
    Result  ReadRawSectors (const std::string & imagePath, std::vector<Byte> & outSectors);

    //  Commits an edited copy of the buffer ReadRawSectors returns.
    Result  WriteSectors   (const std::string & imagePath, const std::vector<Byte> & edited);

    //  Command-line verbs, through the runner.
    Result  Get      (const std::string & imagePath, const std::string & name, Encoding encoding, const std::string & hostPath,
                      size_t catalogIndex = kNoIndex);
    Result  Put      (const std::string & imagePath, const std::string & hostPath, const std::string & name,
                      const std::string & typeName, bool hasLoadAddress, Word loadAddress, Encoding encoding);
    Result  Delete   (const std::string & imagePath, const std::string & name, size_t catalogIndex = kNoIndex);
    Result  Boot     (const std::string & imagePath, const std::string & name, size_t catalogIndex = kNoIndex);
    Result  Krunch   (const std::string & imagePath);
    Result  Test     (const std::string & imagePath);
    Result  Create   (const std::string & imagePath, const NewDiskRequest & request);

    //  Directories, on the volumes that have them. Mkdir makes the directories
    //  along the path that are not there yet; Rmdir takes the whole subtree,
    //  and a locked entry within it only with `force`.
    Result  Mkdir    (const std::string & imagePath, const std::string & path);
    Result  Rmdir    (const std::string & imagePath, const std::string & path, bool force);

    //  What a removal would remove, for a confirmation to show before one.
    Result  BuildRemovalPlan (const std::string & imagePath, const std::string & path, DirectoryRemovalPlan & outPlan);
    Result  Init             (const std::string & imagePath, const NewDiskRequest & request);

    Result  SectorRead  (const std::string & imagePath, Numbering numbering, int track, int sector, int count, const std::string & hostPath);
    Result  SectorWrite (const std::string & imagePath, const std::string & hostPath, Numbering numbering, int track, int sector);
    Result  BlockRead   (const std::string & imagePath, int block, int count, const std::string & hostPath);
    Result  BlockWrite  (const std::string & imagePath, const std::string & hostPath, int block);

    //  Writes through the volume layer, for what the command line cannot say.
    Result  WritePayload (const std::string & imagePath, const std::string & name, const FilePayload & payload);

    //  An Apple Pascal file's bytes replaced in the blocks it has, at the
    //  same size; the directory isn't changed.
    Result  RewriteFile  (const std::string & imagePath, const std::string & name, std::span<const Byte> bytes);
    Result  Rename       (const std::string & imagePath, const std::string & from, const std::string & to,
                          size_t catalogIndex = kNoIndex);
    Result  SetAttributes (const std::string & imagePath, const std::string & name, const FileAttributes & attributes,
                           size_t catalogIndex = kNoIndex);

    //  The name in the volume directory header, or a DOS 3.3 volume's number,
    //  which a .nib or .woz image also has in every address field.
    Result  SetVolumeName   (const std::string & imagePath, const std::string & name);
    Result  SetVolumeNumber (const std::string & imagePath, Byte number);

    //  The options a command-line invocation of this verb would parse to.
    static CommandLineOptions  MakeOptions (Command command, const std::string & imagePath);

    //  A volume-layer refusal in the words a user reads, as the reason in
    //  "Unable to read HELLO: it is locked". A damaged file's is in the terms
    //  of kind's file system.
    static std::string  DescribeVolumeRefusal (HRESULT hr, VolumeKind kind);

private:
    //  Counts the sectors a read touches that the image's decode did not
    //  recover, each once.
    class LostSectorCounter : public ISectorReadObserver
    {
    public:
        explicit LostSectorCounter (const SectorDecodeReport & report) : m_report (report) {}

        void  OnSectorRead (size_t sector) override;
        int   GetCount     () const { return (int) m_lost.size(); }

    private:
        const SectorDecodeReport  & m_report;
        std::set<size_t>            m_lost;
    };

    Result  RunCommand (const CommandLineOptions & options);
    Result  OpenVolume (const std::string & imagePath, DiskImageSession::OpenedImage & outOpened, bool requireFilesystem = true);


    VolumeKind  GetChoice (const std::string & imagePath) const;

    Result  CommitEdit (const std::string & imagePath, const DiskImageSession::OpenedImage & opened,
                        const std::vector<Byte> & edited, const std::optional<Byte> & addressVolume = std::nullopt);

    //  A change to a ProDOS or HFS volume on a partition of a card, made by
    //  the block through CardVolumeEdit. False, with nothing done, for any
    //  other image. `failure` begins the message when the change fails.
    using CardEditFn = std::function<HRESULT (const IVolume & volume, VolumeKind kind, BlockBuffer & outEdited)>;

    bool  TryEditCardVolume (const std::string & imagePath, const std::string & failure, const CardEditFn & edit, Result & outResult);

    static void  FillNewDisk (const NewDiskRequest & request, CommandLineOptions & inOutOptions);

    static FilePath  MakeEntryPath (VolumeKind kind, const std::string & name, size_t catalogIndex);

    void  ApplyIndex (size_t catalogIndex, CommandLineOptions & inOutOptions);

    //  A large block image opened for Read, reused by the reads that follow
    //  within kReuseMs while the file's size and time match, so copying out
    //  a folder reads the catalog once.
    struct OpenBlockVolume
    {
        std::string                   path;
        VolumeKind                    choice   = VolumeKind::Unknown;
        FileStamp                     stamp;
        uint64_t                      openedMs = 0;
        std::unique_ptr<IBlockStore>  store;
        std::unique_ptr<IVolume>      volume;
        VolumeKind                    kind     = VolumeKind::Unknown;
    };

    static constexpr uint64_t  kReuseMs = 2000;

    bool  TryOpenBlockVolume   (const std::string & imagePath);
    void  ForgetBlockVolume    ();

    IDiskFileIo              & m_fileIo;
    IIntentChannel           * m_intentChannel = nullptr;
    const FilesystemChoices  * m_choices       = nullptr;
    std::mutex                 m_openLock;
    OpenBlockVolume            m_open;
    bool                       m_isImageKept   = false;
};
