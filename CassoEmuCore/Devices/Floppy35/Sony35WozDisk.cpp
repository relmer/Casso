#include "Pch.h"

#include "Devices/Floppy35/Sony35WozDisk.h"

#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Devices/BlockDevice/IReplayMedia.h"
#include "Devices/Disk/CommitPlan.h"
#include "Devices/Disk/DurableCommit.h"
#include "Devices/Disk/IDiskFileIo.h"
#include "Devices/Disk/PackedImage.h"
#include "Devices/Disk/SavedImage.h"
#include "Devices/Floppy35/Gcr35Track.h"
#include "Machines/Apple2/Common/WozLoader.h"





static constexpr int  s_kSides = 2;





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35WozDisk::Load
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35WozDisk::Load (IDiskFileIo * fileIo, const std::string & path, const std::vector<Byte> & bytes, const WriteProtectInfo & hostProtect, std::wstring & outError)
{
    HRESULT                 hr       = S_OK;
    WozLoader::Description  about;
    bool                    isLoaded = false;



    WozLoader::Describe (bytes, about);

    if (!about.isWoz || about.diskType != WozLoader::kDiskType35)
    {
        outError = (about.isWoz && about.diskType == WozLoader::kDiskType525) ? L"Cannot mount a 5.25-inch image in a 3.5-inch drive."
                                                                               : L"The WOZ image isn't a 3.5-inch disk.";
        CBREx (false, HRESULT_FROM_WIN32 (ERROR_BAD_FORMAT));
    }

    m_image.LoadFromBytes (DiskFormat::Woz, bytes, path);
    isLoaded = m_image.IsLoaded();

    if (!isLoaded)
    {
        outError = L"The WOZ image's tracks don't load.";
        CBREx (false, HRESULT_FROM_WIN32 (ERROR_BAD_FORMAT));
    }

    m_sides       = (about.info.sides == 1) ? 1 : s_kSides;
    m_isProtected = about.writeProtected || hostProtect.Any();
    m_fileIo      = fileIo;
    m_path        = path;

    SetBytes (bytes);
    NoteStamp();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35WozDisk::MountSaved
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35WozDisk::MountSaved (const SavedImage & saved, const std::vector<Byte> & content)
{
    HRESULT       hr    = S_OK;
    std::wstring  error;



    hr = Load (nullptr, saved.path, content, {}, error);
    CHREx (hr, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    m_savedIdentity = saved.identity;
    m_packed        = saved.image;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35WozDisk::SetBytes
//
////////////////////////////////////////////////////////////////////////////////

void Sony35WozDisk::SetBytes (std::vector<Byte> bytes)
{
    m_bytes = std::make_shared<const std::vector<Byte>> (std::move (bytes));
    m_packed.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35WozDisk::ReadTrack
//
//  The WOZ track at TMAP entry track * 2 + side, or a blank track of the
//  zone's length where the entry is empty.
//
////////////////////////////////////////////////////////////////////////////////

void Sony35WozDisk::ReadTrack (int track, int side, std::vector<Byte> & outBits)
{
    int     slot  = m_image.GetMappedSlot (track * s_kSides + side);
    size_t  count = (slot >= 0) ? m_image.GetTrackBitCount (slot) : 0;



    outBits.assign ((count != 0) ? count : Gcr35Track::GetTrackBits (track), 0);

    for (size_t i = 0; i < count; i++)
    {
        outBits[i] = m_image.ReadBit (slot, i);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35WozDisk::Flush
//
//  Each written track's bits replace the WOZ track at TMAP entry track * 2 +
//  side, a new track where the entry is empty, and the image replaces its
//  file in one step: after an interruption the file is the old one or the
//  new one. A file another program changed isn't written, and the flush fails
//  with ERROR_FILE_INVALID. After a failure, the next flush writes the tracks.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35WozDisk::Flush (const Tracks & tracks, std::set<int> & dirty, bool isHeld)
{
    HRESULT               hr       = S_OK;
    bool                  hasDirty = !dirty.empty() || m_hasUnwrittenTracks;
    bool                  isFileOk = false;
    std::vector<Byte>     bytes;
    CommitPlan::Progress  progress = {};



    BAIL_OUT_IF (!hasDirty, S_OK);

    for (int key : dirty)
    {
        const std::vector<Byte>  & bits = tracks.at (key);
        int                        slot = m_image.GetMappedSlot (key);

        if (slot < 0)
        {
            slot = m_image.GetTrackCount();
            m_image.EnsureTrackSlots (slot + 1);
            m_image.SetQuarterTrackSlot (key, slot);
        }

        m_image.ResizeTrack (slot, bits.size());

        for (size_t i = 0; i < bits.size(); i++)
        {
            m_image.WriteBit (slot, i, bits[i]);
        }
    }

    dirty.clear();

    //  A disk in memory doesn't write a file.
    BAIL_OUT_IF (m_fileIo == nullptr, S_OK);

    m_hasUnwrittenTracks = true;

    BAIL_OUT_IF (isHeld, S_OK);

    isFileOk = !HasChangedOnHost();
    CBREx (isFileOk, HRESULT_FROM_WIN32 (ERROR_FILE_INVALID));

    hr = m_image.Serialize (bytes);
    CHR (hr);

    hr = DurableCommit::Commit (*m_fileIo, m_path, bytes, 0, CommitMode::Replace, progress);
    CHR (hr);

    m_hasUnwrittenTracks = false;

    SetBytes (std::move (bytes));
    NoteStamp();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35WozDisk::SaveState
//
//  The image's path, then the image. A keyframe has the image's first path,
//  as BlockDeviceMedia::SaveState writes it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35WozDisk::SaveState (StateWriter & writer) const
{
    const std::string  & path = (writer.IsKeyframe() && !m_formerPaths.empty()) ? m_formerPaths.front() : m_path;



    writer.WriteUInt32 (static_cast<uint32_t> (path.size()));
    writer.WriteBytes  (reinterpret_cast<const Byte *> (path.data()), path.size());

    return m_image.SaveState (writer);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35WozDisk::LoadState
//
//  A state saved with another image is bad data. The file of a disk that is on
//  one can have other tracks after it, so the next flush writes them.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35WozDisk::LoadState (StateReader & reader)
{
    HRESULT      hr         = S_OK;
    uint32_t     pathLength = 0;
    bool         isPath     = false;
    std::string  path;



    reader.ReadUInt32 (pathLength);
    CBREx (pathLength <= MAX_PATH * 4, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    path.resize (pathLength);
    reader.ReadBytes (reinterpret_cast<Byte *> (path.data()), pathLength);

    isPath = path == m_path || std::find (m_formerPaths.begin(), m_formerPaths.end(), path) != m_formerPaths.end();
    CBREx (isPath, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    hr = m_image.LoadState (reader);
    CHR (hr);

    m_hasUnwrittenTracks = m_fileIo != nullptr;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35WozDisk::CopyForReplay
//
//  The WOZ file as last read or written.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35WozDisk::CopyForReplay (ReplayBlockMedia & outCopy)
{
    outCopy                   = {};
    outCopy.path              = m_path;
    outCopy.formerPaths       = m_formerPaths;
    outCopy.protect.imageFlag = m_isProtected;
    outCopy.isWoz             = true;
    outCopy.content           = m_bytes;

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35WozDisk::ReturnToFile
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35WozDisk::ReturnToFile (IDiskFileIo & fileIo, bool isFileChanged)
{
    HRESULT               hr       = S_OK;
    bool                  isSame   = false;
    std::vector<Byte>     bytes;
    DiskImage             onFile;
    CommitPlan::Progress  progress = {};



    BAIL_OUT_IF (!IsInMemory(), S_OK);

    hr = fileIo.ReadAllBytes (m_path, bytes);
    CHR (hr);

    onFile.LoadFromBytes (DiskFormat::Woz, bytes, m_path);
    isSame = onFile.IsLoaded() && IsSameTracks (m_image, onFile);

    if (!isSame)
    {
        CBREx (!isFileChanged, STG_E_NOTCURRENT);
        CBREx (!m_isProtected, HRESULT_FROM_WIN32 (ERROR_WRITE_PROTECT));

        hr = m_image.Serialize (bytes);
        CHR (hr);

        hr = DurableCommit::Commit (fileIo, m_path, bytes, 0, CommitMode::Replace, progress);
        CHR (hr);
    }

    m_fileIo             = &fileIo;
    m_hasUnwrittenTracks = false;

    SetBytes (std::move (bytes));
    NoteStamp();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35WozDisk::SaveToNewFile
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35WozDisk::SaveToNewFile (IDiskFileIo & fileIo, const std::string & path)
{
    HRESULT            hr    = S_OK;
    std::vector<Byte>  bytes;



    hr = m_image.Serialize (bytes);
    CHR (hr);

    hr = fileIo.WriteAllBytes (path, bytes);
    CHR (hr);

    m_formerPaths.push_back (std::move (m_path));
    m_path               = path;
    m_fileIo             = &fileIo;
    m_hasUnwrittenTracks = false;

    SetBytes (std::move (bytes));
    NoteStamp();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35WozDisk::SaveImage
//
//  The image is the file as last read or written, and the machine's state has
//  every track. Tracks that differ from the file's aren't flushed: a write, or
//  an earlier state loaded over the disk.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35WozDisk::SaveImage (SavedImage & outImage)
{
    HRESULT    hr         = S_OK;
    bool       isInMemory = IsInMemory();
    DiskImage  onFile;



    if (m_packed == nullptr)
    {
        hr = PackedImage::Pack (*m_bytes, m_packed);
        CHR (hr);
    }

    onFile.LoadFromBytes (DiskFormat::Woz, *m_bytes, m_path);

    outImage.kind               = SavedImageKind::Floppy35Woz;
    outImage.path               = m_path;
    outImage.identity           = isInMemory ? m_savedIdentity : ImageIdentity { m_stamp, true };
    outImage.hasUnflushedWrites = isInMemory || HasChangedOnHost() || !IsSameTracks (m_image, onFile);
    outImage.image              = m_packed;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35WozDisk::UseFile
//
//  The first path stays first, since every keyframe of the disk has it.
//
////////////////////////////////////////////////////////////////////////////////

void Sony35WozDisk::UseFile (const std::string & path)
{
    bool  isListed = std::ranges::contains (m_formerPaths, m_path);



    if (path != m_path)
    {
        if (!isListed)
        {
            m_formerPaths.push_back (m_path);
        }

        m_path = path;
    }

    ForgetFile();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35WozDisk::ReturnSavedToFile
//
//  With the file as it was at the save and nothing unflushed, the file isn't
//  read.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35WozDisk::ReturnSavedToFile (IDiskFileIo & fileIo, const WriteProtectInfo & hostProtect, bool hasUnflushedWrites)
{
    HRESULT  hr         = S_OK;
    bool     isInMemory = IsInMemory();
    bool     isCurrent  = m_savedIdentity.Matches (ImageIdentity::Read (fileIo, m_path));
    bool     canWrite   = !hostProtect.Any();



    CBREx (isInMemory, HRESULT_FROM_WIN32 (ERROR_INVALID_STATE));
    CBREx (canWrite || !isCurrent || !hasUnflushedWrites, HRESULT_FROM_WIN32 (ERROR_WRITE_PROTECT));

    if (isCurrent && !hasUnflushedWrites)
    {
        m_fileIo = &fileIo;
        NoteStamp();
    }
    else
    {
        hr = ReturnToFile (fileIo, !isCurrent);
        CHR (hr);
    }

    m_isProtected = m_isProtected || hostProtect.Any();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35WozDisk::MoveToMemory
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Sony35WozDisk::MoveToMemory (IDiskFileIo & fileIo)
{
    (void) fileIo;

    if (!IsInMemory())
    {
        m_savedIdentity = ImageIdentity { m_stamp, true };
        m_fileIo        = nullptr;
    }

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35WozDisk::HasChangedOnHost
//
////////////////////////////////////////////////////////////////////////////////

bool Sony35WozDisk::HasChangedOnHost()
{
    FileStamp  now;
    HRESULT    hr  = (m_fileIo != nullptr) ? m_fileIo->Stat (m_path, now) : E_FAIL;



    return m_fileIo != nullptr && (FAILED (hr) || now.sizeBytes != m_stamp.sizeBytes || now.modifiedUnix != m_stamp.modifiedUnix);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35WozDisk::NoteStamp
//
////////////////////////////////////////////////////////////////////////////////

void Sony35WozDisk::NoteStamp()
{
    HRESULT  hr = (m_fileIo != nullptr) ? m_fileIo->Stat (m_path, m_stamp) : S_OK;



    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35WozDisk::IsSameTracks
//
////////////////////////////////////////////////////////////////////////////////

bool Sony35WozDisk::IsSameTracks (const DiskImage & a, const DiskImage & b)
{
    bool  isSame = true;
    int   slotA  = 0;
    int   slotB  = 0;



    for (int key = 0; isSame && key < Gcr35Track::kTracks * s_kSides; key++)
    {
        slotA  = a.GetMappedSlot (key);
        slotB  = b.GetMappedSlot (key);
        isSame = (slotA < 0) == (slotB < 0);

        if (isSame && slotA >= 0)
        {
            isSame = a.GetTrackBitCount (slotA) == b.GetTrackBitCount (slotB) && a.GetTrackBits (slotA) == b.GetTrackBits (slotB);
        }
    }

    return isSame;
}
