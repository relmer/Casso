#include "Pch.h"

#include "Devices/Disk/Inspector/InspectorImageLoader.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/Store/DiskFileCommit.h"
#include "Devices/Disk/Store/DiskSourceFormat.h"
#include "Devices/Disk/MountDiagnosis.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorImageLoader::LoadFile
//
//  The file's bytes and its read-only attribute, then the same load as
//  LoadBytes. A file that cannot be read says so.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT InspectorImageLoader::LoadFile (const std::string & utf8Path, std::shared_ptr<const DiskCopy> & outCopy, std::wstring & outReason)
{
    HRESULT       hr         = S_OK;
    std::wstring  widePath   = TextEncoding::Utf8ToWide (utf8Path);
    DWORD         attributes = GetFileAttributesW (widePath.c_str());
    bool          isReadOnly = attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_READONLY) != 0;
    vector<Byte>  bytes;



    outCopy = nullptr;

    hr = DiskFileCommit::ReadFileBytes (utf8Path, bytes);
    CHRF (hr, outReason = std::format (L"{} could not be read.", fs::path (widePath).filename().wstring()));

    hr = LoadBytes (bytes, utf8Path, isReadOnly, outCopy, outReason);
    CHR (hr);

    AddSectorListFile (utf8Path, outCopy);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorImageLoader::AddSectorListFile
//
//  A WOZ written since the list went into META has it there; a sector
//  image, or an older WOZ, has it only in the file beside it.
//
////////////////////////////////////////////////////////////////////////////////

void InspectorImageLoader::AddSectorListFile (const std::string & utf8Path, std::shared_ptr<const DiskCopy> & ioCopy)
{
    vector<Byte>  list;
    HRESULT       hr     = S_OK;



    if (ioCopy == nullptr || !ioCopy->unreadable.empty() || !ioCopy->unconfirmed.empty())
    {
        return;
    }

    hr = DiskFileCommit::ReadFileBytes (utf8Path + DiskCopy::kListSuffix, list);

    if (FAILED (hr))
    {
        return;
    }

    auto  listed = std::make_shared<DiskCopy> (*ioCopy);

    DiskCopy::ParseSectorListFile (std::string (list.begin(), list.end()), listed->unreadable, listed->unconfirmed);
    ioCopy = listed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorImageLoader::LoadBytes
//
//  The extension gives the format, as for a mount; the reason for a file
//  the loader cannot take is the mount's own, after the file's name.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT InspectorImageLoader::LoadBytes (const vector<Byte> & bytes, const std::string & utf8Path, bool isReadOnly,
                                         std::shared_ptr<const DiskCopy> & outCopy, std::wstring & outReason)
{
    HRESULT         hr     = S_OK;
    DiskFormat      format = DiskFormat::Dsk;
    std::wstring    name   = fs::path (TextEncoding::Utf8ToWide (utf8Path)).filename().wstring();
    MountDiagnosis  diagnosis;
    DiskImage       image;



    outCopy = nullptr;
    outReason.clear();

    hr = DiskSourceFormat::GetSourceFormatByExtension (utf8Path, format);
    CHRF (hr, outReason = std::format (L"{} is not a disk image Casso opens.", name));

    image.LoadFromBytes (format, bytes, utf8Path);

    if (!image.IsLoaded())
    {
        diagnosis = DiskSourceFormat::ClassifyLoadFailure (format, bytes);
        outReason = diagnosis.FormatSentence (name);
        CHR (E_FAIL);
    }

    outCopy = DiskCopy::MakeFromImage (image, MakeMediaId(), utf8Path, bytes.size(), isReadOnly);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorImageLoader::ApplyWrites
//
//  The image loads as LoadBytes loads it, the writes go in with the
//  editor's policy, all or none, and the image is serialized again.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT InspectorImageLoader::ApplyWrites (const vector<Byte> & bytes, const std::string & utf8Path, std::span<const SectorWrite> writes,
                                           vector<Byte> & outBytes, std::wstring & outReason)
{
    HRESULT                   hr     = S_OK;
    DiskFormat                format = DiskFormat::Dsk;
    std::wstring              name   = fs::path (TextEncoding::Utf8ToWide (utf8Path)).filename().wstring();
    DiskImage                 image;
    vector<SectorWriteError>  errors;
    bool                      isRead = false;



    outBytes.clear();
    outReason.clear();

    hr = DiskSourceFormat::GetSourceFormatByExtension (utf8Path, format);
    CHRF (hr, outReason = std::format (L"{} is not a disk image Casso opens.", name));

    image.LoadFromBytes (format, bytes, utf8Path);
    isRead = image.IsLoaded();
    CBRF (isRead, outReason = std::format (L"{} could not be read as a disk image.", name));

    hr = SectorFieldWriter::Write (image, writes, SectorWritePolicy::Editor, errors);
    CHRF (hr, outReason = errors.empty() ? std::wstring (L"The sectors could not be written") : TextEncoding::Utf8ToWide (SectorFieldWriter::Describe (errors.front())));

    hr = image.Serialize (outBytes);
    CHRF (hr, outReason = L"The disk could not be saved in its format");

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorImageLoader::MakeMediaId
//
////////////////////////////////////////////////////////////////////////////////

uint64_t InspectorImageLoader::MakeMediaId()
{
    static std::atomic<uint64_t>  s_next = kFirstMediaId;



    return s_next++;
}
