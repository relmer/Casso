#pragma once

#include "Pch.h"

#include "Devices/Disk/ExternalChangePolicy.h"
#include "Devices/Disk/SavedImage.h"

class ISavedImageDrive;
class MachineStorage;
class StateSaveProgress;





////////////////////////////////////////////////////////////////////////////////
//
//  RestoredImage
//
//  A hard disk or 3.5-inch disk after a state is loaded, or after its file
//  changed while the machine ran: its file, and where the disk is now. Same is
//  a disk back on its file. Changed is a file with other contents, and the
//  drive has the state's disk or the guest's. Unavailable is a file that didn't
//  open or can't be written. NotWritten is a file that is the same but
//  couldn't get the guest's writes, and SavedBeside is one whose disk was then
//  saved to a new file. OnlyInMemory is one that a temporary machine didn't
//  open, whose disk was saved to a new file. NotEjected is a disk that stays in
//  its drive since its writes couldn't be saved anywhere.
//
//  `newPath` is the file beside it that the disk was saved to, when it had
//  writes the first file didn't, and is empty otherwise. `isInDrive` is false
//  for a disk that another one replaces. `isMixed` is true for a disk that
//  couldn't be read whole before the change, so some of its blocks can be the
//  changed file's. `imageId` is MachineStorage::GetImageId's number for the
//  disk that a question is about.
//
////////////////////////////////////////////////////////////////////////////////

enum class RestoredImageFile
{
    Same,
    Changed,
    Unavailable,
    NotWritten,
    SavedBeside,
    OnlyInMemory,
    NotEjected,
    FileNewer,
    LostInHistory,          // part of the history couldn't be replayed
    LeftInBranch,           // the user went on from a point in the past, and the later writes are in no file
    LostUnsaved,            // the later writes are in no branch and in no file
    SavedFromHistory,       // the later writes are in newPath, and the disk in the drive isn't
    BranchFile,             // after a switch, the disk is on its branch's file, newPath
};


struct RestoredImage
{
    bool               isHardDisk = true;
    int                slot       = 0;
    int                drive      = 0;
    std::string        path;
    std::string        newPath;
    RestoredImageFile  file       = RestoredImageFile::Same;
    bool               isInMemory = false;
    ChangeFound        found      = ChangeFound::OnStateLoad;
    bool               isInDrive  = true;
    bool               isMixed    = false;
    bool               isCut      = true;     // for FileNewer: a replay failed
    uint64_t           imageId    = 0;
    uint64_t           lostId     = 0;        // MachineStorage::GetLostDisks, for changes that are in no file
    HRESULT            error      = S_OK;     // the save that failed, for changes that are in no file
};





////////////////////////////////////////////////////////////////////////////////
//
//  SavedImageLoader
//
//  The hard disks and 3.5-inch disks of a machine state, saved from a
//  machine's drives and loaded into them. A load that fails puts each drive's
//  disk back as it was. No image file is written until the whole state is
//  loaded.
//
////////////////////////////////////////////////////////////////////////////////

class SavedImageLoader
{
public:
    SavedImageLoader (MachineStorage & storage, const std::vector<SavedImage> & images);

    //  `outUnread` is the path of the disk that failed. A disk whose file
    //  can't be read is saved when all of it is in memory.
    static HRESULT  Collect (MachineStorage & storage, std::vector<SavedImage> & outImages, std::string & outUnread, StateSaveProgress * progress);

    //  Unpacks each image, without a change to the machine. A bad image fails
    //  with ERROR_INVALID_DATA. The machine has the cards the state was saved
    //  with, so an image without a drive is a Casso bug.
    HRESULT  Prepare ();

    //  Writes pending changes to the files of the disks in the drives, and
    //  saves the disks that are only in memory, as MachineStorage::FlushImages
    //  does. `outUnsaved` is the path of the first disk that couldn't be saved.
    HRESULT  Flush   (std::string & outUnsaved);

    //  Puts the state's disks in the drives, in memory, and empties the other
    //  drives. Undo puts back the disks from before.
    HRESULT  Mount   ();
    void     Undo    ();

    //  Releases the disks from before, then puts each of the state's disks
    //  back on its file. On a temporary machine, a disk goes back on its file
    //  only if a drive was on that file before the load, and stays in memory
    //  otherwise.
    void     Finish  (std::vector<RestoredImage> & outRestored);

    //  Puts a disk in memory back on the file at restored.path, or saves it to
    //  a new file when it has unflushed writes that the file doesn't, and sets
    //  the rest of `restored`.
    static void  ReturnToFile (MachineStorage & storage, ISavedImageDrive & drive, bool hasUnflushedWrites, RestoredImage & restored);

    //  Saves a disk in memory to a new file when it has unflushed writes, and
    //  sets where it is now in `restored`.
    static void  SaveBeside   (MachineStorage & storage, ISavedImageDrive & drive, bool hasUnflushedWrites, RestoredImage & restored);

private:
    MachineStorage                                         & m_storage;
    const std::vector<SavedImage>                          & m_images;
    std::vector<ISavedImageDrive *>                          m_drives;       // m_images' drives, in the same order
    std::vector<std::shared_ptr<const std::vector<Byte>>>    m_contents;
};
