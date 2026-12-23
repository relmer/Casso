#pragma once

#include "Pch.h"

#include "Devices/Disk/SavedImage.h"
#include "Devices/Disk/StateLoadKind.h"

class ISavedImageDrive;
class MachineStorage;
class StateSaveProgress;





////////////////////////////////////////////////////////////////////////////////
//
//  RestoredImage
//
//  A hard disk or 3.5-inch disk after a state is loaded: its file, and where
//  the disk is now. Same is a disk back on its file. Changed is a file with
//  other contents, and the drive has the state's disk. Used is a changed file
//  that an automatic resume put in the drive in place of the state's disk.
//  Unavailable is a file that didn't open or can't be written.
//
//  `newPath` is the file beside it that the state's disk was saved to, when
//  it had writes the first file didn't, and is empty otherwise.
//
////////////////////////////////////////////////////////////////////////////////

enum class RestoredImageFile
{
    Same,
    Changed,
    Used,
    Unavailable,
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

    static HRESULT  Collect (MachineStorage & storage, std::vector<SavedImage> & outImages, StateSaveProgress * progress);

    //  Unpacks each image, and fails when the machine doesn't have a drive for
    //  one. Doesn't change the machine.
    HRESULT  Prepare ();

    //  Writes pending changes to the files of the disks in the drives.
    void     Flush   ();

    //  Puts the state's disks in the drives, in memory, and empties the other
    //  drives. Undo puts back the disks from before.
    HRESULT  Mount   ();
    void     Undo    ();

    //  Releases the disks from before, then puts each of the state's disks
    //  back on its file.
    void     Finish  (StateLoadKind kind, std::vector<RestoredImage> & outRestored);

private:
    RestoredImage  ReturnToFile   (ISavedImageDrive & drive, const SavedImage & saved, StateLoadKind kind);
    bool           TryUseFile     (const SavedImage & saved);

    MachineStorage                                         & m_storage;
    const std::vector<SavedImage>                          & m_images;
    std::vector<ISavedImageDrive *>                          m_drives;       // m_images' drives, in the same order
    std::vector<std::shared_ptr<const std::vector<Byte>>>    m_contents;
};
