#pragma once

#include "Pch.h"

#include "Core/IMachineState.h"
#include "Devices/Disk/IDiskImage.h"
#include "Devices/Disk/ImageIdentity.h"
#include "Devices/Disk/OnlyInMemoryText.h"
#include "Devices/Disk/SavedImage.h"
#include "Shell/SavedImageLoader.h"

class DiskImage;
class DiskImageStore;
class MachineHost;





////////////////////////////////////////////////////////////////////////////////
//
//  SavedDisk
//
//  One disk a machine state file carries: the bay it was in, the path of the
//  image file it was mounted from, and the whole image as the machine held
//  it, writes not yet saved to the file included. From section version 3, also
//  the size and time of the image file as the machine last read or wrote it,
//  and whether the image had writes the file did not. A state from before
//  that has no identity.
//
////////////////////////////////////////////////////////////////////////////////

struct SavedDisk
{
    int                slot               = 0;
    int                drive              = 0;
    DiskFormat         format             = DiskFormat::Dsk;
    std::string        path;
    std::vector<Byte>  image;
    ImageIdentity      identity;
    bool               hasUnflushedWrites = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStateContents
//
//  A machine state file, read: which machine and ROM set saved it, the disks
//  in it, the machine's own state blob (MachineStateStream::SaveState), and from
//  version 2 the time it was saved (a UTC FILETIME as one 64-bit value) and
//  a PNG thumbnail of the screen, and from version 6 the bytes of the
//  history section, empty when the file has none (SavedHistory). A
//  version-1 state has a zero time and no thumbnail.
//
//  From section version 4 it also has the hard disks' and 3.5-inch disks'
//  images. A state from before that has hasImages false: its drives read
//  their image files.
//
////////////////////////////////////////////////////////////////////////////////

struct MachineStateContents
{
    std::wstring            machineName;
    uint64_t                romIdentity = 0;
    std::vector<SavedDisk>  disks;
    std::vector<Byte>       machineState;
    uint64_t                savedAtUtc  = 0;
    std::vector<Byte>       thumbnailPng;
    std::vector<Byte>       historySection;
    bool                    hasImages   = false;
    std::vector<SavedImage> images;
};





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStateError
//
//  Why a state could not be saved or loaded: a short label and the rule
//  behind it, as complete sentences.
//
////////////////////////////////////////////////////////////////////////////////

struct MachineStateError
{
    std::string  label;
    std::string  detail;
};





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStateFile
//
//  The whole machine as a file the user keeps: pause, save, and resume later,
//  in this session or another. Everything here works on bytes; the caller
//  reads and writes the file.
//
//  The file is a fixed header and a payload:
//
//    magic           8 bytes   "CASSOSTA"
//    format version  2 bytes
//    reserved        2 bytes   zero
//    payload size    8 bytes   from version 5, without the disk images
//    payload hash    8 bytes   StateHash over the payload as stored
//    payload         a StateWriter section 'SFIL': the machine name, the ROM
//                    identity, each mounted disk (bay, format, path, image
//                    bytes), the machine state blob, and from version 2 the
//                    time it was saved and a PNG thumbnail of the screen.
//                    From version 3 each disk also has its file's identity
//                    and whether it had writes not yet in the file. From
//                    version 4 a list of the disk images follows
//    disk images     from version 5, each hard disk's and 3.5-inch disk's
//                    image, packed by itself, in the order of the list
//
//  Version 4 is the oldest that loads: an earlier state's machine state blob
//  has no list of the cards it was saved with (MachineCards).
//
//  From version 3 the payload is stored compressed: its size before
//  compression (8 bytes), then the section packed with the Windows
//  Compression API's MSZIP algorithm (deflate) in buffer mode.
//
//  From version 6 a history section may follow the disk images, which the
//  payload size and hash do not cover; SavedHistory checks it.
//
//  All values are little-endian. The size and hash are checked before
//  anything is read, so a damaged or cut-short file fails to load before the
//  machine is touched.
//
////////////////////////////////////////////////////////////////////////////////

class MachineStateFile
{
public:
    static constexpr const wchar_t *  kExtension           = L"cassostate";
    static constexpr uint16_t         kFormatVersion       = 6;
    static constexpr uint16_t         kOldestFormatVersion = 4;   // earlier states have no list of their cards
    static constexpr HRESULT          kOldFormat           = HRESULT_FROM_WIN32 (ERROR_UNSUPPORTED_TYPE);
    static constexpr size_t           kHeaderSize          = 28;
    static constexpr uint32_t         kPayloadTag          = IMachineState::MakeTag ('S', 'F', 'I', 'L');
    static constexpr uint16_t         kPayloadVersion      = 4;

    static HRESULT  Build (MachineHost & machine, std::vector<Byte> & outBytes, MachineStateError & outError);
    static HRESULT  Build (MachineHost & machine, const std::vector<Byte> & thumbnailPng, std::vector<Byte> & outBytes, MachineStateError & outError, class StateSaveProgress * progress = nullptr);
    static HRESULT  Build (MachineHost & machine, const std::vector<Byte> & thumbnailPng, const std::vector<Byte> & historySection, std::vector<Byte> & outBytes, MachineStateError & outError, class StateSaveProgress * progress = nullptr);

    //  A file's bytes from what is in it. A state or an image too large to
    //  load fails here.
    static HRESULT  Write (const MachineStateContents & contents, std::vector<Byte> & outBytes, MachineStateError & outError);

    //  The disk images are checked and left packed.
    static HRESULT  Parse (const std::vector<Byte> & bytes, MachineStateContents & outContents, MachineStateError & outError);
    static HRESULT  Check (const MachineHost & machine, const MachineStateContents & contents, MachineStateError & outError);
    static HRESULT  Apply (MachineHost & machine, const MachineStateContents & contents, MachineStateError & outError);

    //  `outImages` gets each hard disk and 3.5-inch disk the state has the
    //  image of, and what became of its file.
    static HRESULT  Apply (MachineHost & machine, const MachineStateContents & contents, std::vector<RestoredImage> & outImages, MachineStateError & outError, bool areDisksSaved = false);

    //  The file's disk images, checked with no machine, so a load fails on a
    //  bad one before it opens the machine that saved the state.
    static HRESULT  CheckDisks (const MachineStateContents & contents, MachineStateError & outError);

    //  Saves every 5.25-inch disk in the bays, and fails when a guest write is
    //  in no file, so a load declined for it changes nothing.
    static HRESULT  SaveDisksFirst (MachineHost & machine, MachineStateError & outError);

    //  The same for the hard disks and 3.5-inch disks.
    static HRESULT  SaveImagesFirst (MachineHost & machine, MachineStateError & outError);

    //  An error from its label and detail.
    static MachineStateError  MakeError        (const char * label, const char * detail);
    static MachineStateError  MakeUnsavedError (const std::string & path, MemoryOnly memory = MemoryOnly::No);

    //  A file name for a save of machineName taken at time.
    static std::wstring  MakeDefaultFileName (const std::wstring & machineName, const SYSTEMTIME & time);

private:
    static MachineStateError  MakeDiskError (HRESULT hr);

    static constexpr size_t    kMagicSize                  = 8;
    static constexpr uint16_t  kFirstVersionWithThumbnail  = 2;
    static constexpr uint16_t  kFirstVersionWithIdentity   = 3;
    static constexpr uint16_t  kFirstVersionWithImages     = 4;
    static constexpr uint16_t  kFirstFormatWithImages      = 5;
    static constexpr uint16_t  kFirstFormatWithHistory     = 6;
    static constexpr size_t    kMostImages                 = 64;
    static constexpr size_t    kMaxUnpackedPayloadBytes    = 512ull * 1024 * 1024;
    static constexpr DWORD     kCompressionAlgorithm       = COMPRESS_ALGORITHM_MSZIP;

    //  An image's bytes in the file, after the payload.
    struct ImageStream
    {
        uint64_t  position = 0;
        uint64_t  size     = 0;
    };

    static void      WriteHeader        (const std::vector<Byte> & payload, std::vector<Byte> & outBytes);
    static HRESULT   CheckHeader        (const std::vector<Byte> & bytes, uint16_t & outVersion, size_t & outPayloadSize, MachineStateError & outError);
    static HRESULT   WriteImageList     (const std::vector<SavedImage> & images, class StateWriter & writer);
    static HRESULT   ReadImageList      (class StateReader & reader, size_t size, MachineStateContents & outContents, std::vector<ImageStream> & outStreams);
    static HRESULT   ReadImageStreams   (std::span<const Byte> bytes, const std::vector<ImageStream> & streams, MachineStateContents & outContents, size_t & outSize);
    static HRESULT   PackPayload        (const std::vector<Byte> & section, std::vector<Byte> & outPayload);
    static HRESULT   UnpackPayload      (const Byte * data, size_t size, std::vector<Byte> & outSection);
    static HRESULT   ReadPayload        (const Byte * data, size_t size, MachineStateContents & outContents, std::vector<ImageStream> & outStreams);
    static void      DiscardDiskWrites  (DiskImageStore & store);
    static HRESULT   RestoreDisks       (MachineHost & machine, const MachineStateContents & contents, std::vector<DiskImage *> & outFlushed);
    static HRESULT   RollBack           (MachineHost & machine, const std::vector<Byte> & before);
    static uint64_t  ReadLittleEndian   (const Byte * data, size_t byteCount);
    static void      AppendLittleEndian (uint64_t value, size_t byteCount, std::vector<Byte> & outBytes);
};
