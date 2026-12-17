#include "Pch.h"

#include "CassoExplorer/Model/DragPayload.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/PascalVolume.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Machines/Apple2/Common/RdosVolume.h"
#include "Machines/Apple2/Common/VolumeImage.h"



//  ProDOS's Integer BASIC type, which the volume layer has no constant for.
static constexpr Byte  s_kProDosTypeInteger = 0xFA;





////////////////////////////////////////////////////////////////////////////////
//
//  DragPayload::CanReceiveFolder
//
////////////////////////////////////////////////////////////////////////////////

bool DragPayload::CanReceiveFolder (VolumeKind kind)
{
    return kind == VolumeKind::ProDos;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DragPayload::ChooseDropEffect
//
////////////////////////////////////////////////////////////////////////////////

DWORD DragPayload::ChooseDropEffect (bool sameVolume, DWORD keyState, DWORD allowed)
{
    bool   control = (keyState & MK_CONTROL) != 0;
    bool   shift   = (keyState & MK_SHIFT)   != 0;
    DWORD  effect  = sameVolume ? DROPEFFECT_MOVE : DROPEFFECT_COPY;



    if (control && !shift)
    {
        effect = DROPEFFECT_COPY;
    }
    else if (shift && !control)
    {
        effect = DROPEFFECT_MOVE;
    }

    if ((allowed & effect) == 0)
    {
        effect = (allowed & DROPEFFECT_COPY) ? DROPEFFECT_COPY
               : (allowed & DROPEFFECT_MOVE) ? DROPEFFECT_MOVE
               :                               DROPEFFECT_NONE;
    }

    return effect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DragPayload::GetHostName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DragPayload::GetHostName (
    const FileEntry        & entry,
    VolumeKind               kind,
    HostFileNaming::Style    style,
    bool                   & outConverted,
    FileFormat               format,
    bool                     raw)
{
    bool  isDos       = kind == VolumeKind::Dos33;
    bool  isApple     = isDos || kind == VolumeKind::ProDos;
    bool  isApplesoft = isApple && (isDos ? (entry.type == Dos33Volume::kTypeApplesoft) : (entry.type == ProDosVolume::kTypeBasic));
    bool  isInteger   = isApple && (isDos ? (entry.type == Dos33Volume::kTypeInteger)   : (entry.type == s_kProDosTypeInteger));
    bool  isText      = isApple ? (isDos ? (entry.type == Dos33Volume::kTypeText) : (entry.type == ProDosVolume::kTypeText))
                                : (kind == VolumeKind::Pascal && entry.type == PascalVolume::kKindText);
    bool  isCpmText   = kind == VolumeKind::Cpm && entry.name.size() > 4 && _stricmp (entry.name.c_str() + (entry.name.size() - 4), ".TXT") == 0;



    if (format != FileFormat::None && style != HostFileNaming::Style::AppleSingle && !raw)
    {
        outConverted = true;

        return HostFileNaming::ForConverted (entry.name, format);
    }

    //  CP/M has no file types, so a .TXT file is text. It keeps its name, and
    //  the $1A padding to the end of its last record is removed.
    if (isCpmText && style != HostFileNaming::Style::AppleSingle && !raw)
    {
        outConverted = true;

        return HostFileNaming::ForConverted (entry.name, ParsedHostName::ConvertedKind::None);
    }

    outConverted = (isApplesoft || isInteger || isText) && style != HostFileNaming::Style::AppleSingle && !raw;

    if (!outConverted)
    {
        return HostFileNaming::ForRaw (entry.name, kind, entry.type, entry.hasLoadAddress || entry.hasAuxType,
                                       entry.hasLoadAddress ? entry.loadAddress : entry.auxType, style);
    }

    if (isApplesoft)
    {
        return HostFileNaming::ForConverted (entry.name, ParsedHostName::ConvertedKind::ApplesoftListing);
    }

    if (isInteger)
    {
        return HostFileNaming::ForConverted (entry.name, ParsedHostName::ConvertedKind::IntegerListing);
    }

    return HostFileNaming::ForConverted (entry.name, ParsedHostName::ConvertedKind::Text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DragPayload::MakeAppleSingle
//
//  AppleSingle dates count from 2000-01-01 UTC; the catalog's from 1970.
//
////////////////////////////////////////////////////////////////////////////////

AppleSingleFile DragPayload::MakeAppleSingle (const FileEntry & entry, VolumeKind kind)
{
    static constexpr int64_t  kUnixSecondsAt2000 = 946684800;
    AppleSingleFile           file;
    bool                      isDos              = kind == VolumeKind::Dos33;



    file.realName      = entry.name;
    file.hasProDosInfo = true;
    file.access        = entry.isLocked ? 0x01 : 0xC3;
    file.fileType      = isDos                                                      ? HostFileNaming::MapDos33ToProDosType (entry.type)
                       : (kind == VolumeKind::Pascal)                               ? HostFileNaming::MapPascalToProDosType (entry.type)
                       : (kind == VolumeKind::Rdos)                                 ? RdosVolume::GetProDosType (entry.type)
                       : (kind == VolumeKind::Cpm || kind == VolumeKind::Gutenberg) ? (Byte) 0
                                                                                    : entry.type;
    file.auxType       = entry.hasLoadAddress ? entry.loadAddress : entry.auxType;

    if (entry.hasModified)
    {
        file.modifyDate = (int32_t) (entry.modifiedUnix - kUnixSecondsAt2000);
    }

    return file;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DragPayload::EncodeCatalogEntries
//
////////////////////////////////////////////////////////////////////////////////

std::string DragPayload::EncodeCatalogEntries (
    const std::string               & sourceImage,
    VolumeKind                        kind,
    const std::vector<std::string>  & catalogPaths)
{
    std::string  bytes;



    bytes += sourceImage;
    bytes += '\n';
    bytes += (kind == VolumeKind::Dos33) ? "dos33" : (kind == VolumeKind::Pascal) ? "pascal" : (kind == VolumeKind::Cpm) ? "cpm" : (kind == VolumeKind::Gutenberg) ? "gutenberg" : (kind == VolumeKind::Rdos) ? "rdos" : (kind == VolumeKind::Infocom) ? "infocom" : "prodos";
    bytes += '\n';

    for (const std::string & path : catalogPaths)
    {
        bytes += path;
        bytes += '\n';
    }

    return bytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DragPayload::DecodeCatalogEntries
//
////////////////////////////////////////////////////////////////////////////////

bool DragPayload::DecodeCatalogEntries (
    const std::string         & bytes,
    std::string               & outSourceImage,
    VolumeKind                & outKind,
    std::vector<std::string>  & outCatalogPaths)
{
    std::vector<std::string>  lines;
    size_t                    start = 0;
    size_t                    end   = 0;



    outSourceImage.clear();
    outKind = VolumeKind::Unknown;
    outCatalogPaths.clear();

    while ((end = bytes.find ('\n', start)) != std::string::npos)
    {
        lines.push_back (bytes.substr (start, end - start));
        start = end + 1;
    }

    if (lines.size() < 2 || lines[0].empty())
    {
        return false;
    }

    outSourceImage = lines[0];

    if (lines[1] == "dos33")          { outKind = VolumeKind::Dos33; }
    else if (lines[1] == "prodos")    { outKind = VolumeKind::ProDos; }
    else if (lines[1] == "pascal")    { outKind = VolumeKind::Pascal; }
    else if (lines[1] == "cpm")       { outKind = VolumeKind::Cpm; }
    else if (lines[1] == "gutenberg") { outKind = VolumeKind::Gutenberg; }
    else if (lines[1] == "rdos")      { outKind = VolumeKind::Rdos; }
    else if (lines[1] == "infocom")   { outKind = VolumeKind::Infocom; }
    else                              { return false; }

    outCatalogPaths.assign (lines.begin() + 2, lines.end());

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DragPayload::AppendEntry
//
//  One descriptor per entry; a directory is its own descriptor followed by
//  everything the lister finds beneath it, paths relative to the drop.
//
////////////////////////////////////////////////////////////////////////////////

void DragPayload::AppendEntry (
    const FileEntry          & entry,
    VolumeKind                 kind,
    HostFileNaming::Style      style,
    const std::wstring       & relativeFolder,
    const std::string        & catalogFolder,
    const DirectoryLister    & listDirectory,
    const FormatFinder       & findFormat,
    bool                       raw,
    int                        depth,
    std::vector<Descriptor>  & inOutDescriptors)
{
    Descriptor     descriptor;
    bool           substituted = false;
    std::string    catalogPath = catalogFolder.empty() ? entry.name : catalogFolder + "/" + entry.name;
    VolumeListing  listing;
    HRESULT        hr          = S_OK;



    descriptor.catalogPath  = catalogPath;
    descriptor.isDirectory  = entry.isDirectory;
    descriptor.catalogIndex = entry.catalogIndex;
    descriptor.entry        = entry;

    if (!entry.isDirectory && findFormat && style != HostFileNaming::Style::AppleSingle && !raw)
    {
        descriptor.format = findFormat (catalogPath, entry);
    }

    if (entry.isDirectory)
    {
        descriptor.relativePath = relativeFolder + HostFileNaming::MakeHostFolderName (entry.name, substituted);
    }
    else
    {
        descriptor.relativePath = relativeFolder + GetHostName (entry, kind, style, descriptor.converted, descriptor.format, raw);
        descriptor.appleSingle  = style == HostFileNaming::Style::AppleSingle;

        if (descriptor.appleSingle)
        {
            descriptor.single = MakeAppleSingle (entry, kind);
        }
    }

    inOutDescriptors.push_back (descriptor);

    if (!entry.isDirectory || !listDirectory || depth >= kMaxDirectoryDepth)
    {
        return;
    }

    hr = listDirectory (catalogPath, listing);

    if (FAILED (hr))
    {
        return;
    }

    for (const FileEntry & child : listing.entries)
    {
        AppendEntry (child, kind, style, descriptor.relativePath + L"\\", catalogPath,
                     listDirectory, findFormat, raw, depth + 1, inOutDescriptors);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DragPayload::Build
//
//  Catalog entries offer the private format and the descriptor pair; disk
//  images and host files offer their paths. Nothing offers all three: a
//  receiver that saw both HDROP and descriptors for one drag could take the
//  images as files and the files as images.
//
////////////////////////////////////////////////////////////////////////////////

DragPayload::Plan DragPayload::Build (
    SourceKind                         source,
    const std::string                & sourceImage,
    VolumeKind                         kind,
    const std::vector<FileEntry>     & entries,
    HostFileNaming::Style              style,
    const DirectoryLister            & listDirectory,
    const std::vector<std::wstring>  & hostPaths,
    const std::string                & catalogFolder,
    const FormatFinder               & findFormat,
    bool                               raw)
{
    Plan                      plan;
    std::vector<std::string>  catalogPaths;



    switch (source)
    {
        case SourceKind::CatalogEntries:
            for (const FileEntry & entry : entries)
            {
                catalogPaths.push_back (catalogFolder.empty() ? entry.name : catalogFolder + "/" + entry.name);

                AppendEntry (entry, kind, style, L"", catalogFolder, listDirectory, findFormat, raw, 0, plan.descriptors);
            }

            plan.privateBytes = EncodeCatalogEntries (sourceImage, kind, catalogPaths);
            plan.formats      = { Format::CatalogEntries, Format::FileDescriptors, Format::FileContents };
            break;

        case SourceKind::DiskImages:
        case SourceKind::HostFiles:
        default:
            plan.hostPaths = hostPaths;
            plan.formats   = { Format::HDrop };
            break;
    }

    return plan;
}
