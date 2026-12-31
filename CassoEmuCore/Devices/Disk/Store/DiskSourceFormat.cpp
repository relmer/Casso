#include "Pch.h"

#include "Devices/Disk/Store/DiskSourceFormat.h"
#include "Devices/Disk/Containers/TwoImgContainer.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/NibbleImageCodec.h"
#include "Machines/Apple2/Common/ThirteenSectorCodec.h"
#include "Machines/Apple2/Common/TrackstarImageCodec.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "Machines/Apple2/Common/WozLoader.h"





////////////////////////////////////////////////////////////////////////////////
//
//  GetSourceFormatByExtension
//
//  Which loader reads a file with this name. Lower-cased ASCII extension
//  match; anything unknown answers E_FAIL so callers can route unsupported
//  types explicitly.
//
//  IT ANSWERS FOR FILES THAT ALREADY EXIST, which is what "source" means here
//  and why the name changed from DetectFormatByExtension. What a NEW image may
//  be written as is a different and shorter list, held beside the blank-disk
//  builder; reaching for this one to answer that question offers containers
//  this tool can read and cannot produce.
//
//  IT ANSWERS THE CONTAINER FAMILY AND NOTHING MORE. For the sector formats
//  the extension settled the geometry too, which made the old name fair. It
//  does not for nibble images: .nib and .nb2 share one enumerator and the track
//  size comes from the file's length. A caller that has a DiskFormat does NOT
//  thereby know how the file is laid out, and must not infer it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskSourceFormat::GetSourceFormatByExtension (const string & path, DiskFormat & outFmt)
{
    HRESULT   hr       = S_OK;
    size_t    pos      = 0;
    string    ext;
    size_t    pathLen  = 0;



    pos     = path.find_last_of ('.');
    pathLen = path.size();

    CBR (pos != string::npos && pos + 1 < pathLen);

    ext = path.substr (pos + 1);

    for (char & ch : ext)
    {
        ch = static_cast<char> (tolower (static_cast<unsigned char> (ch)));
    }

    if (ext == "dsk")
    {
        outFmt = DiskFormat::Dsk;
    }
    else if (ext == "do")
    {
        outFmt = DiskFormat::Do;
    }
    else if (ext == "po")
    {
        outFmt = DiskFormat::Po;
    }
    else if (ext == "woz")
    {
        outFmt = DiskFormat::Woz;
    }
    else if (ext == "nib" || ext == "nb2")
    {
        //  Both names, one format. Which of the two track sizes the file holds
        //  is decided by its LENGTH at load, not here -- either size circulates
        //  under either name, so the extension cannot be trusted to say.
        outFmt = DiskFormat::Nib;
    }
    else if (ext == "app")
    {
        outFmt = DiskFormat::App;
    }
    else if (ext == "d13")
    {
        outFmt = DiskFormat::D13;
    }
    else
    {
        hr = E_FAIL;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSourceFormat
//
//  A .do file is DOS order by definition. A .dsk file is usually DOS order,
//  and some are in ProDOS order.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskSourceFormat::GetSourceFormat (const string & path, const vector<Byte> & bytes, DiskFormat & outFmt)
{
    HRESULT  hr = GetSourceFormatByExtension (path, outFmt);



    if (SUCCEEDED (hr) && outFmt == DiskFormat::Dsk && IsProDosOrder (bytes))
    {
        outFmt = DiskFormat::Po;
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsProDosOrder
//
//  Only a volume found in ProDOS order and not in DOS order counts. A disk
//  with neither, such as a game with a loader of its author's design, is DOS
//  order.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskSourceFormat::IsProDosOrder (const vector<Byte> & bytes)
{
    vector<Byte>  sectors;
    bool          isProDosOrder = false;



    if (bytes.size() == (size_t) NibbleFormat::kImageByteSize && !HasVolume (bytes))
    {
        VolumeImage::ProDosFileToDosLogical (bytes, sectors);
        isProDosOrder = HasVolume (sectors);
    }

    return isProDosOrder;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasVolume
//
//  Whether the sectors, in DOS order, have a ProDOS, SOS or Pascal directory
//  or a DOS 3.3 catalog. The VTOC and the first catalog sector are at the
//  same place in both orders, so the catalog's second sector is checked.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskSourceFormat::HasVolume (const vector<Byte> & sectors)
{
    constexpr int       kCatalogTrack  = 17;
    constexpr int       kSecondSector  = 14;
    constexpr int       kThirdSector   = 13;
    size_t              second         = Dos33Skeleton::GetSectorOffset (kCatalogTrack, kSecondSector);
    bool                hasVolume      = sectors[second + 1] == kCatalogTrack && sectors[second + 2] == kThirdSector;
    vector<VolumeKind>  kinds;



    VolumeImage::DetectFilesystems (sectors, kinds);

    for (VolumeKind kind : kinds)
    {
        hasVolume = hasVolume || kind == VolumeKind::ProDos || kind == VolumeKind::Pascal;
    }

    return hasVolume;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsTwoImgExtension
//
////////////////////////////////////////////////////////////////////////////////

bool DiskSourceFormat::IsTwoImgExtension (const string & path)
{
    wstring  extension = fs::path (path).extension().wstring();



    return _wcsicmp (extension.c_str(), L".2mg") == 0 || _wcsicmp (extension.c_str(), L".2img") == 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResolveFormat
//
//  A file with a .woz extension is only ever a WOZ, as ImageClassifier takes
//  it. A 2IMG payload the size of a 400K or 800K disk is a good image for a
//  different drive, so its message is about the drive.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskSourceFormat::ResolveFormat (
    const string        & path,
    const vector<Byte>  & bytes,
    DiskFormat          & outFmt,
    MountDiagnosis      & outDiagnosis)
{
    constexpr size_t  k400KBytes = 400 * 1024;
    constexpr size_t  k800KBytes = 800 * 1024;



    HRESULT       hr       = S_OK;
    HRESULT       hrName   = GetSourceFormat (path, bytes, outFmt);
    bool          isWoz    = SUCCEEDED (hrName) && outFmt == DiskFormat::Woz;
    bool          isTwoImg = !isWoz && (TwoImgContainer::IsTwoImg (bytes) || IsTwoImgExtension (path));
    bool          hasData  = !bytes.empty();
    bool          is35     = false;
    TwoImgHeader  header;
    vector<Byte>  payload;
    string        problem;



    outDiagnosis              = MountDiagnosis();
    outDiagnosis.fileByteSize = bytes.size();

    if (!isTwoImg)
    {
        CHRF (hrName, (hr = hrName, outDiagnosis.failure = MountFailure::UnknownExtension));

        outDiagnosis.format = outFmt;

        BAIL_OUT_IF (true, S_OK);
    }

    CBRFEx (hasData, HRESULT_FROM_WIN32 (ERROR_BAD_LENGTH), outDiagnosis.failure = MountFailure::EmptyFile);

    hr = TwoImgContainer::Extract525 (bytes, header, payload, outFmt, problem);

    if (FAILED (hr))
    {
        is35                 = payload.size() == k400KBytes || payload.size() == k800KBytes;
        outDiagnosis.failure = is35 ? MountFailure::Not525 : MountFailure::MalformedTwoImg;
        outDiagnosis.problem = problem;
    }

    CHR (hr);

    outDiagnosis.format = outFmt;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsMountableImageExtension
//
//  The question every file filter in the product should be asking, answered
//  by the same code that routes the mount.
//
//  There used to be a second list. `Casso/Ui/DriveWidgetState.h` carried its
//  own array of extensions for the drag-and-drop filter and the disk picker,
//  and it held one -- `.nib` -- that the routing below has never handled. A
//  file that passed the filter and then failed to load produced no message at
//  all: the mount runs on the CPU thread and its result is dropped, so the
//  disk simply never appeared. Asking the router directly is what makes that
//  class of disagreement unrepresentable rather than merely fixed.
//
//  A rejected extension is an ordinary answer here, not a failure, so the
//  detector's E_FAIL is read as `false` and goes no further.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskSourceFormat::IsMountableImageExtension (const string & path)
{
    HRESULT     hr  = S_OK;
    DiskFormat  fmt = DiskFormat::Dsk;



    hr = GetSourceFormatByExtension (path, fmt);

    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsMountableImageExtension  (wide)
//
//  The overload the interface actually calls. Narrowing happens here, once,
//  rather than at each filter -- a per-call-site conversion is the seam the
//  two answers would drift apart through next.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskSourceFormat::IsMountableImageExtension (const wstring & path)
{
    string  narrowed = fs::path (path).string();



    return IsMountableImageExtension (narrowed);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClassifyLoadFailure
//
//  What a refused load was, from the bytes and the format alone.
//
//  THE FALLBACK IS Unrecognized RATHER THAN None. A load that failed for a
//  reason none of the tests below names must not report "nothing went wrong":
//  that is the degraded state that reads as a healthy one, and it would surface
//  as a mount failure whose message says no failure occurred. Today nothing
//  reaches it -- the sector path fails only on length and the WOZ path is
//  classified by its own loader -- and it is here so that a future loader with
//  a new refusal is reported generically instead of falsely.
//
////////////////////////////////////////////////////////////////////////////////

MountDiagnosis DiskSourceFormat::ClassifyLoadFailure (DiskFormat fmt, const vector<Byte> & bytes)
{
    MountDiagnosis  diagnosis;
    HRESULT         hrGeometry  = S_OK;
    size_t          size        = bytes.size();
    size_t          sectorSize  = fmt == DiskFormat::D13 ? ThirteenSectorCodec::kImageByteSize : (size_t) NibbleFormat::kImageByteSize;
    size_t          trackSize   = 0;
    int             trackCount  = 0;
    bool            hasNibble   = false;
    bool            isTrackstar = false;
    bool            isSized     = size == sectorSize;



    diagnosis.format       = fmt;
    diagnosis.fileByteSize = size;
    diagnosis.failure      = MountFailure::Unrecognized;

    // Emptiness outranks everything: a zero-byte file is the wrong size for
    // every container, and "there is nothing in it" is the more useful thing
    // to say than an arithmetic comparison against 143,360.
    if (size == 0)
    {
        diagnosis.failure = MountFailure::EmptyFile;
    }
    else if (fmt == DiskFormat::Woz)
    {
        diagnosis.failure = WozLoader::ClassifyLoadFailure (bytes);
    }
    else if (fmt == DiskFormat::Nib)
    {
        //  Two valid lengths rather than one, and a content check that is the
        //  only one this format allows: a file carrying no high bit anywhere
        //  cannot be read by any drive. Anything past that is indistinguishable
        //  from a real image without booting it.
        hasNibble  = NibbleImageCodec::HasAnyNibble (bytes);
        hrGeometry = NibbleImageCodec::ResolveGeometry (size, trackSize);
        isSized    = SUCCEEDED (hrGeometry);

        if (!isSized)
        {
            diagnosis.failure = MountFailure::WrongSizeForNibble;
        }
        else if (!hasNibble)
        {
            diagnosis.failure = MountFailure::NotANibbleStream;
        }
    }
    else if (fmt == DiskFormat::App)
    {
        hrGeometry  = TrackstarImageCodec::ResolveTrackCount (size, trackCount);
        isSized     = SUCCEEDED (hrGeometry);
        isTrackstar = TrackstarImageCodec::IsTrackstarImage (bytes);

        if (!isSized)
        {
            diagnosis.failure = MountFailure::WrongSizeForTrackstar;
        }
        else if (!isTrackstar)
        {
            diagnosis.failure = MountFailure::MalformedTrackstar;
        }
    }
    else if (!isSized)
    {
        diagnosis.failure = MountFailure::WrongSizeForFormat;
    }

    return diagnosis;
}





