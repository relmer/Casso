#include "Pch.h"

#include "Shell/MachineStateFile.h"

#include "Core/StateHash.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Debugger/Reverse/SnapshotCompressor.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Shell/MachineHost.h"





//  The first eight bytes of every machine state file.
static constexpr Byte  s_kMagic[] =
{
    'C', 'A', 'S', 'S', 'O', 'S', 'T', 'A',
};





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStateFile::Build
//
//  A state with no thumbnail.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStateFile::Build (
    MachineHost        & machine,
    std::vector<Byte>  & outBytes,
    MachineStateError  & outError)
{
    HRESULT            hr = S_OK;
    std::vector<Byte>  noThumbnail;



    hr = Build (machine, noThumbnail, outBytes, outError);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStateFile::Build
//
//  A state with no history section.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStateFile::Build (
    MachineHost              & machine,
    const std::vector<Byte>  & thumbnailPng,
    std::vector<Byte>        & outBytes,
    MachineStateError        & outError)
{
    HRESULT            hr = S_OK;
    std::vector<Byte>  noHistory;



    hr = Build (machine, thumbnailPng, noHistory, outBytes, outError);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStateFile::Build
//
//  The machine as a file's bytes. Run on the thread that owns the machine.
//  Each mounted disk is written whole from memory, so writes the guest made
//  that are not yet saved to the image file are in the state, and no image
//  file is read or written. The current time and thumbnailPng, which may be
//  empty, are written after the machine's state, and the payload is stored
//  compressed. historySection, which may be empty, follows the payload as
//  it is.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStateFile::Build (
    MachineHost              & machine,
    const std::vector<Byte>  & thumbnailPng,
    const std::vector<Byte>  & historySection,
    std::vector<Byte>        & outBytes,
    MachineStateError        & outError)
{
    HRESULT                   hr          = S_OK;
    DiskImageStore          & store       = machine.GetDiskStore();
    const std::wstring      & name        = machine.GetCurrentMachineName();
    StateWriter               state;
    StateWriter               payload;
    std::vector<SavedDisk>    disks;
    SavedDisk                 disk;
    DiskImage               * image       = nullptr;
    int                       slot        = 0;
    int                       drive       = 0;
    FILETIME                  now         = {};
    ULARGE_INTEGER            savedAt     = {};
    std::vector<Byte>         packed;



    outBytes.clear();

    GetSystemTimeAsFileTime (&now);
    savedAt.LowPart  = now.dwLowDateTime;
    savedAt.HighPart = now.dwHighDateTime;

    hr = machine.GetStateStream().SaveState (state);
    CHRF (hr, outError = MakeError ("state not saved", "The machine's state could not be read."));

    for (slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        for (drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            image = store.IsMounted (slot, drive) ? store.GetImage (slot, drive) : nullptr;

            if (image == nullptr)
            {
                continue;
            }

            disk        = SavedDisk();
            disk.slot   = slot;
            disk.drive  = drive;
            disk.format = image->GetSourceFormat();
            disk.path   = store.GetSourcePath (slot, drive);

            hr = image->Serialize (disk.image);
            CHRF (hr, outError = MakeError ("disk not saved", "A mounted disk has data its image format cannot store, so the state was not saved."));

            disk.identity           = store.GetSharedState (slot, drive)->GetIdentity();
            disk.hasUnflushedWrites = image->IsDirty();

            disks.push_back (std::move (disk));
        }
    }

    payload.BeginSection (kPayloadTag, kPayloadVersion);
    payload.WriteUInt32 (static_cast<uint32_t> (name.size()));

    for (wchar_t ch : name)
    {
        payload.WriteWord (static_cast<Word> (ch));
    }

    payload.WriteUInt64 (machine.GetRomIdentity());
    payload.WriteUInt32 (static_cast<uint32_t> (disks.size()));

    for (const SavedDisk & saved : disks)
    {
        payload.WriteByte   (static_cast<Byte> (saved.slot));
        payload.WriteByte   (static_cast<Byte> (saved.drive));
        payload.WriteByte   (static_cast<Byte> (saved.format));
        payload.WriteUInt32 (static_cast<uint32_t> (saved.path.size()));
        payload.WriteBytes  (reinterpret_cast<const Byte *> (saved.path.data()), saved.path.size());
        payload.WriteUInt32 (static_cast<uint32_t> (saved.image.size()));
        payload.WriteBytes  (saved.image.data(), saved.image.size());
        payload.WriteBool   (saved.identity.recorded);
        payload.WriteUInt64 (saved.identity.stamp.sizeBytes);
        payload.WriteUInt64 (static_cast<uint64_t> (saved.identity.stamp.modifiedUnix));
        payload.WriteBool   (saved.hasUnflushedWrites);
    }

    payload.WriteUInt32 (static_cast<uint32_t> (state.GetBytes().size()));
    payload.WriteBytes  (state.GetBytes().data(), state.GetBytes().size());
    payload.WriteUInt64 (savedAt.QuadPart);
    payload.WriteUInt32 (static_cast<uint32_t> (thumbnailPng.size()));
    payload.WriteBytes  (thumbnailPng.data(), thumbnailPng.size());

    hr = payload.EndSection();
    CHRA (hr);

    hr = PackPayload (payload.GetBytes(), packed);
    CHRF (hr, outError = MakeError ("state not saved", "The machine's state could not be compressed."));

    WriteHeader (packed, outBytes);

    outBytes.insert (outBytes.end(), historySection.begin(), historySection.end());

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStateFile::Parse
//
//  Reads a file's bytes without touching any machine. The header and the
//  payload hash are checked first, so a damaged or cut-short file fails here
//  with ERROR_INVALID_DATA, and a file a newer Casso wrote with
//  ERROR_REVISION_MISMATCH, whether the header or the payload section has
//  the newer version, and a file from a test build before version 4 with
//  kOldFormat. The payload is unpacked after those checks. The bytes after
//  the payload are the history section, unchecked here.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStateFile::Parse (
    const std::vector<Byte>  & bytes,
    MachineStateContents     & outContents,
    MachineStateError        & outError)
{
    HRESULT             hr       = S_OK;
    bool                isNewer  = false;
    uint16_t            version  = 0;
    size_t              size     = 0;
    std::vector<Byte>   section;



    outContents = MachineStateContents();

    hr = CheckHeader (bytes, version, size, outError);
    CHR (hr);

    outContents.historySection.assign (bytes.begin() + (ptrdiff_t) (kHeaderSize + size), bytes.end());

    hr = UnpackPayload (bytes.data() + kHeaderSize, size, section);
    CHRF (hr, outError = MakeError ("damaged state file", "The state file is incomplete or was modified."));

    hr      = ReadPayload (section.data(), section.size(), outContents);
    isNewer = hr == HRESULT_FROM_WIN32 (ERROR_REVISION_MISMATCH);
    CBRFEx (!isNewer, hr, outError = MakeError ("newer state format", "The file was saved by a newer version of Casso."));
    CHRF   (hr,       outError = MakeError ("damaged state file", "The file is not a complete Casso machine state."));

Error:
    if (FAILED (hr))
    {
        outContents = MachineStateContents();
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStateFile::Check
//
//  Whether the state can load on this machine, checked without changing
//  it: the machine kind and ROM identity that saved it, and every disk it
//  carries.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStateFile::Check (
    const MachineHost           & machine,
    const MachineStateContents  & contents,
    MachineStateError           & outError)
{
    HRESULT  hr            = S_OK;
    bool     isSameMachine = contents.machineName == machine.GetCurrentMachineName();
    bool     isSameRoms    = contents.romIdentity == machine.GetRomIdentity();



    CBRFEx (isSameMachine, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA),
            outError = MakeError ("different machine", "The state was saved by another kind of machine. Open that machine before loading it."));

    CBRFEx (isSameRoms, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA),
            outError = MakeError ("different ROM images", "The state was saved with different ROM images than this machine has."));

    hr = CheckDisks (contents, outError);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStateFile::Apply
//
//  Puts a parsed state into the machine, which must already be the machine
//  kind that saved it. Check runs first, so a refused state changes
//  nothing. Then the disks in the bays are flushed, as a machine switch
//  flushes them, each bay is given the state's disk or emptied, and the
//  machine's state is loaded over them. The state's disks are built from
//  the bytes in the state. An image file is read only when its size or time
//  differs from the save, to compare it with those bytes.
//
//  The load marks a track as written when its bits differ from the ones built
//  from the state's bytes, which is also true of a track the guest wrote and
//  Casso flushed before the save. The mark is cleared on the disks whose
//  files had every write, so a changed file is not taken for a conflict.
//
//  A device's section newer than this build reads is a newer format, as a
//  newer payload section is in Parse: a build that raised one device's state
//  version writes a file whose header and payload this build reads.
//
//  A LOAD THAT FAILS PART WAY LEAVES THE MACHINE AS IT WAS, bays included.
//  The machine is saved before the bays are touched, and the disks that
//  leave them are kept rather than dropped until the load has worked. A
//  failure loads that save back, which puts the same disks in the same bays,
//  points the drives at them and restores the rest of the machine.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStateFile::Apply (
    MachineHost                 & machine,
    const MachineStateContents  & contents,
    StateLoadKind                 kind,
    MachineStateError           & outError)
{
    HRESULT              hr           = S_OK;
    HRESULT              hrRollBack   = S_OK;
    DiskImageStore     & store        = machine.GetDiskStore();
    bool                 wasRetaining = store.IsRetainingMedia();
    bool                 isStaged     = false;
    bool                 isNewer      = false;
    StateReader          reader (contents.machineState);
    StateWriter               before;
    std::vector<DiskImage *>  flushed;



    hr = Check (machine, contents, outError);
    CHR (hr);

    // The disks leaving the bays keep the writes made to them, as on a
    // machine switch.
    hr = store.GetFlusher().FlushAll();
    IGNORE_RETURN_VALUE (hr, S_OK);

    hr = machine.GetStateStream().SaveState (before);
    CHRF (hr, outError = MakeError ("state not loaded", "The machine's state in the file could not be read, so nothing was loaded."));

    store.SetMediaRetention (true);
    isStaged = true;

    hr = RestoreDisks (machine, contents, kind, flushed);
    CHRF (hr, outError = MakeError ("disk not restored", "A disk in the state file could not be mounted."));

    hr      = machine.GetStateStream().LoadStateOverMountedMedia (reader);
    isNewer = hr == HRESULT_FROM_WIN32 (ERROR_REVISION_MISMATCH);
    CBRFEx (!isNewer, hr, outError = MakeError ("newer state format", "A device in the file was saved by a newer version of Casso."));
    CHRF   (hr,       outError = MakeError ("state not loaded", "The machine's state could not be read from the file."));

    for (DiskImage * image : flushed)
    {
        image->ClearDirty();
    }

    // The host connections open when the state was saved are gone, and the
    // ones open now are from the state just replaced, so each is closed.
    machine.GetHostInput().DropConnections();

Error:
    if (FAILED (hr) && isStaged)
    {
        hrRollBack = RollBack (machine, before.GetBytes());
        IGNORE_RETURN_VALUE (hrRollBack, S_OK);
    }

    // Turning retention off lets go of the disks kept above, and only of
    // them: it was off when the load began.
    if (isStaged && !wasRetaining)
    {
        store.SetMediaRetention (false);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStateFile::MakeError
//
////////////////////////////////////////////////////////////////////////////////

MachineStateError MachineStateFile::MakeError (
    const char  * label,
    const char  * detail)
{
    MachineStateError  error;



    error.label  = label;
    error.detail = detail;

    return error;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStateFile::MakeDefaultFileName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring MachineStateFile::MakeDefaultFileName (
    const std::wstring  & machineName,
    const SYSTEMTIME    & time)
{
    return std::format (L"{} {:04}-{:02}-{:02} {:02}{:02}{:02}.{}",
                        machineName,
                        time.wYear,
                        time.wMonth,
                        time.wDay,
                        time.wHour,
                        time.wMinute,
                        time.wSecond,
                        kExtension);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStateFile::WriteHeader
//
////////////////////////////////////////////////////////////////////////////////

void MachineStateFile::WriteHeader (
    const std::vector<Byte>  & payload,
    std::vector<Byte>        & outBytes)
{
    constexpr size_t  kWordBytes  = sizeof (uint16_t);
    constexpr size_t  kQuadBytes  = sizeof (uint64_t);



    outBytes.clear();
    outBytes.reserve (kHeaderSize + payload.size());
    outBytes.insert  (outBytes.end(), std::begin (s_kMagic), std::end (s_kMagic));

    AppendLittleEndian (kFormatVersion,                         kWordBytes, outBytes);
    AppendLittleEndian (0,                                      kWordBytes, outBytes);
    AppendLittleEndian (payload.size(),                         kQuadBytes, outBytes);
    AppendLittleEndian (StateHash::Hash (payload.data(), payload.size()), kQuadBytes, outBytes);

    outBytes.insert (outBytes.end(), payload.begin(), payload.end());
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStateFile::CheckHeader
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStateFile::CheckHeader (
    const std::vector<Byte>  & bytes,
    uint16_t                 & outVersion,
    size_t                   & outPayloadSize,
    MachineStateError        & outError)
{
    constexpr size_t  kVersionOffset = kMagicSize;
    constexpr size_t  kSizeOffset    = kMagicSize + 2 * sizeof (uint16_t);
    constexpr size_t  kHashOffset    = kSizeOffset + sizeof (uint64_t);
    HRESULT           hr             = S_OK;
    bool              isLongEnough   = bytes.size() >= kHeaderSize;
    bool              hasMagic       = false;
    uint64_t          version        = 0;
    bool              isKnownVersion = false;
    bool              isCurrent      = false;
    uint64_t          payloadSize    = 0;
    uint64_t          hash           = 0;
    bool              isWholeFile    = false;
    bool              isIntact       = false;



    CBRFEx (isLongEnough, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), outError = MakeError ("not a machine state", "The file is too short to be a Casso machine state."));

    hasMagic = std::equal (std::begin (s_kMagic), std::end (s_kMagic), bytes.begin());
    CBRFEx (hasMagic, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), outError = MakeError ("not a machine state", "The file is not a Casso machine state."));

    version        = ReadLittleEndian (bytes.data() + kVersionOffset, sizeof (uint16_t));
    isKnownVersion = version <= kFormatVersion;
    CBRFEx (isKnownVersion, HRESULT_FROM_WIN32 (ERROR_REVISION_MISMATCH), outError = MakeError ("newer state format", "The file was saved by a newer version of Casso."));

    isCurrent = version >= kOldestFormatVersion;
    CBRFEx (isCurrent, kOldFormat, outError = MakeError ("old state format", "The file was saved by a test build of Casso whose states can't be loaded."));

    outVersion = static_cast<uint16_t> (version);

    payloadSize = ReadLittleEndian (bytes.data() + kSizeOffset, sizeof (uint64_t));
    hash        = ReadLittleEndian (bytes.data() + kHashOffset, sizeof (uint64_t));

    //  From version 5 a history section may follow the payload.
    isWholeFile = (version >= kFirstVersionWithHistory) ? payloadSize <= bytes.size() - kHeaderSize : payloadSize == bytes.size() - kHeaderSize;
    CBRFEx (isWholeFile, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), outError = MakeError ("damaged state file", "The state file is incomplete or was modified."));

    isIntact = hash == StateHash::Hash (bytes.data() + kHeaderSize, static_cast<size_t> (payloadSize));
    CBRFEx (isIntact, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), outError = MakeError ("damaged state file", "The state file was modified after it was saved."));

    outPayloadSize = static_cast<size_t> (payloadSize);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStateFile::PackPayload
//
//  The stored payload for format version 3: the section's size, then the
//  section compressed.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStateFile::PackPayload (
    const std::vector<Byte>  & section,
    std::vector<Byte>        & outPayload)
{
    HRESULT             hr         = S_OK;
    SnapshotCompressor  compressor (kCompressionAlgorithm);
    std::vector<Byte>   packed;



    outPayload.clear();

    hr = compressor.Compress (section.data(), section.size(), packed);
    CHR (hr);

    outPayload.reserve (sizeof (uint64_t) + packed.size());
    AppendLittleEndian (section.size(), sizeof (uint64_t), outPayload);
    outPayload.insert  (outPayload.end(), packed.begin(), packed.end());

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStateFile::UnpackPayload
//
//  The section from a version 3 payload. A size past
//  kMaxUnpackedPayloadBytes fails before anything is allocated, so a damaged
//  size field cannot request gigabytes; a stream that does not unpack to
//  exactly that size fails with ERROR_INVALID_DATA.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStateFile::UnpackPayload (
    const Byte         * data,
    size_t               size,
    std::vector<Byte>  & outSection)
{
    HRESULT             hr         = S_OK;
    SnapshotCompressor  compressor (kCompressionAlgorithm);
    bool                hasSize    = size >= sizeof (uint64_t);
    uint64_t            unpacked   = 0;
    bool                fits       = false;



    outSection.clear();

    CBREx (hasSize, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    unpacked = ReadLittleEndian (data, sizeof (uint64_t));
    fits     = unpacked <= kMaxUnpackedPayloadBytes;
    CBREx (fits, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    hr = compressor.Decompress (data + sizeof (uint64_t), size - sizeof (uint64_t), static_cast<size_t> (unpacked), outSection);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStateFile::ReadPayload
//
//  Every length is checked against what is left before anything is sized
//  from it, and the payload must be read to its last byte.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStateFile::ReadPayload (
    const Byte            * data,
    size_t                  size,
    MachineStateContents  & outContents)
{
    HRESULT      hr         = S_OK;
    StateReader  reader (data, size);
    uint16_t     version    = 0;
    uint32_t     count      = 0;
    uint32_t     length     = 0;
    uint32_t     i          = 0;
    uint64_t     modified   = 0;
    Word         ch         = 0;
    Byte         value      = 0;
    bool         fits       = false;
    bool         isAtEnd    = false;
    SavedDisk    disk;



    hr = reader.BeginSection (kPayloadTag, kPayloadVersion, version);
    CHR (hr);

    reader.ReadUInt32 (count);
    fits = count <= size;
    CBREx (fits, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (i = 0; i < count; i++)
    {
        reader.ReadWord (ch);
        outContents.machineName.push_back (static_cast<wchar_t> (ch));
    }

    reader.ReadUInt64 (outContents.romIdentity);
    reader.ReadUInt32 (count);

    fits = count <= DiskBayTable::kSlotCount * DiskBayTable::kDriveCount;
    CBREx (fits, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (i = 0; i < count; i++)
    {
        disk = SavedDisk();

        reader.ReadByte (value);
        disk.slot = value;
        reader.ReadByte (value);
        disk.drive = value;
        reader.ReadByte (value);
        disk.format = static_cast<DiskFormat> (value);

        fits = value < static_cast<Byte> (DiskFormat::Count);
        CBREx (fits, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        reader.ReadUInt32 (length);
        fits = length <= size;
        CBREx (fits, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        disk.path.resize (length);
        reader.ReadBytes (reinterpret_cast<Byte *> (disk.path.data()), length);

        reader.ReadUInt32 (length);
        fits = length <= size;
        CBREx (fits, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        disk.image.resize (length);
        reader.ReadBytes (disk.image.data(), length);

        // Version 3 adds the image file's identity and the unflushed flag.
        if (version >= kFirstVersionWithIdentity)
        {
            reader.ReadBool   (disk.identity.recorded);
            reader.ReadUInt64 (disk.identity.stamp.sizeBytes);
            reader.ReadUInt64 (modified);
            reader.ReadBool   (disk.hasUnflushedWrites);

            disk.identity.stamp.modifiedUnix = static_cast<int64_t> (modified);
        }

        outContents.disks.push_back (std::move (disk));
    }

    reader.ReadUInt32 (length);
    fits = length <= size;
    CBREx (fits, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outContents.machineState.resize (length);
    reader.ReadBytes (outContents.machineState.data(), length);

    // Version 2 adds the time the state was saved and its thumbnail.
    if (version >= kFirstVersionWithThumbnail)
    {
        reader.ReadUInt64 (outContents.savedAtUtc);
        reader.ReadUInt32 (length);

        fits = length <= size;
        CBREx (fits, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        outContents.thumbnailPng.resize (length);
        reader.ReadBytes (outContents.thumbnailPng.data(), length);
    }

    hr = reader.EndSection();
    CHR (hr);

    isAtEnd = reader.IsAtEnd();
    CBREx (isAtEnd, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStateFile::CheckDisks
//
//  Each disk goes in a bay the store has, no bay twice, and its bytes load
//  as an image of its format, so restoring them cannot fail part way.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStateFile::CheckDisks (
    const MachineStateContents  & contents,
    MachineStateError           & outError)
{
    constexpr size_t              kBayCount = DiskBayTable::kSlotCount * DiskBayTable::kDriveCount;
    HRESULT                       hr        = S_OK;
    std::array<bool, kBayCount>   isTaken   = {};
    bool                          isValid   = false;
    bool                          wasTaken  = false;
    size_t                        bay       = 0;
    std::unique_ptr<DiskImage>    scratch;



    for (const SavedDisk & disk : contents.disks)
    {
        isValid = disk.slot >= 0 && disk.slot < DiskBayTable::kSlotCount && disk.drive >= 0 && disk.drive < DiskBayTable::kDriveCount;
        CBRFEx (isValid, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), outError = MakeError ("damaged state file", "The state file has a disk for a drive Casso does not have."));

        bay = static_cast<size_t> (disk.slot * DiskBayTable::kDriveCount + disk.drive);
        wasTaken = isTaken[bay];
        CBRFEx (!wasTaken, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), outError = MakeError ("damaged state file", "The state file has two disks for one drive."));

        isTaken[bay] = true;

        scratch = std::make_unique<DiskImage>();
        scratch->LoadFromBytes (disk.format, disk.image, disk.path);

        isValid = scratch->IsLoaded();
        CBRFEx (isValid, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), outError = MakeError ("damaged disk in state", "A disk in the state file is not a readable disk image."));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStateFile::RestoreDisks
//
//  Each bay gets the state's disk, or is emptied when the state had none
//  there. The bays were flushed before, so an eject here writes nothing.
//  outFlushed gets the images with a saved file identity and no writes
//  missing from the file.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStateFile::RestoreDisks (
    MachineHost                 & machine,
    const MachineStateContents  & contents,
    StateLoadKind                 kind,
    std::vector<DiskImage *>    & outFlushed)
{
    HRESULT            hr     = S_OK;
    DiskImageStore   & store  = machine.GetDiskStore();
    const SavedDisk  * saved  = nullptr;
    DiskImage        * image  = nullptr;
    int                slot   = 0;
    int                drive  = 0;



    for (slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        for (drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            saved = nullptr;

            for (const SavedDisk & disk : contents.disks)
            {
                if (disk.slot == slot && disk.drive == drive)
                {
                    saved = &disk;
                }
            }

            if (saved != nullptr)
            {
                hr = store.MountRestored (slot, drive, saved->path, saved->format, saved->image, saved->identity, saved->hasUnflushedWrites, kind);
                CHR (hr);

                image = store.GetImage (slot, drive);

                if (saved->identity.recorded && !image->IsDirty())
                {
                    outFlushed.push_back (image);
                }
            }
            else if (store.IsMounted (slot, drive))
            {
                store.Eject (slot, drive);
            }
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStateFile::RollBack
//
//  Loads back the save Apply took before it changed the bays. The disks that
//  save recorded were kept when they left the bays, so the load seats them
//  again, and the disks the failed load mounted are retired in their place.
//  It is this machine's own state, saved moments ago, so a failure here is a
//  Casso bug.
//
//  The load seats the disks without a bay change, so each bay it changed is
//  reported afterward. The failed load's own mounts and ejects were reported,
//  and without the reports the drive doors, sounds and debug events would be
//  left as that load set them: a drive it emptied and the rollback refilled
//  would keep its motor sound off until the next real insert.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineStateFile::RollBack (
    MachineHost              & machine,
    const std::vector<Byte>  & before)
{
    HRESULT                  hr     = S_OK;
    DiskImageStore         & store  = machine.GetDiskStore();
    std::vector<uint64_t>    seated;
    int                      slot   = 0;
    int                      drive  = 0;
    StateReader              reader (before);



    for (slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        for (drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            seated.push_back (store.GetMediaId (slot, drive));
        }
    }

    hr = machine.GetStateStream().LoadState (reader);
    CHRA (hr);

    for (slot = 0; slot < DiskBayTable::kSlotCount; slot++)
    {
        for (drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            store.ReportSeatedMedia (slot, drive, seated[slot * DiskBayTable::kDriveCount + drive]);
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStateFile::ReadLittleEndian
//
////////////////////////////////////////////////////////////////////////////////

uint64_t MachineStateFile::ReadLittleEndian (
    const Byte  * data,
    size_t        byteCount)
{
    uint64_t  value = 0;
    size_t    i     = 0;



    for (i = 0; i < byteCount; i++)
    {
        value |= static_cast<uint64_t> (data[i]) << (i * CHAR_BIT);
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStateFile::AppendLittleEndian
//
////////////////////////////////////////////////////////////////////////////////

void MachineStateFile::AppendLittleEndian (
    uint64_t            value,
    size_t              byteCount,
    std::vector<Byte> & outBytes)
{
    size_t  i = 0;



    for (i = 0; i < byteCount; i++)
    {
        outBytes.push_back (static_cast<Byte> (value >> (i * CHAR_BIT)));
    }
}





