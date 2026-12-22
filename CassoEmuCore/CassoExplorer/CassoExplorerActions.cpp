#include "Pch.h"

#include "CassoExplorer/CassoExplorerActions.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "Machines/Apple2/Common/DiskImageConverter.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "CassoExplorer/InspectorWindowSet.h"
#include "Devices/Disk/Archives/WrappedImageFileIo.h"
#include "Devices/Disk/Inspector/Blocks/BlockImageFile.h"
#include "CassoExplorer/Model/BasicConversion.h"
#include "CassoExplorer/Model/DiskMessageText.h"
#include "CassoExplorer/Model/ContentSniffer.h"
#include "CassoExplorer/Model/CopyOutConversion.h"
#include "CassoExplorer/Model/BasicListingOutput.h"
#include "CassoExplorer/Model/PreviewDecoder.h"
#include "CassoExplorer/Model/DragPayload.h"
#include "CassoExplorer/Model/FilesystemChoices.h"
#include "CassoExplorer/Model/HostFolderReader.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Common/CpmVolume.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/PascalVolume.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "FileTypes/FileFormatTable.h"
#include "CassoExplorer/Browser/BrowserRowPaths.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::CassoExplorerActions
//
////////////////////////////////////////////////////////////////////////////////

CassoExplorerActions::CassoExplorerActions (CassoExplorerBrowser & browser, IFileSystem & fs)
    : m_browser (browser),
      m_fs      (fs)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::GetListVerbs
//
//  Files in an image can be copied out, deleted, renamed and booted; the
//  image itself always takes more files. Disk images in a host folder can be
//  opened and handed to Casso.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<ActionsTypes::Verb> CassoExplorerActions::GetListVerbs() const
{
    std::vector<Verb>          verbs;
    std::vector<FileEntry>     entries;
    std::wstring               wrapped;
    size_t                     selected    = m_browser.GetSelectedRows().size();
    Location                   location    = m_browser.GetLocation();
    Location                   rowLocation;
    bool                       nested      = location.kind == Location::Kind::DiskDirectory && !location.innerPath.empty();
    bool                       onDisk      = location.kind == Location::Kind::HostFolder || m_browser.GetSelection().AreSelectedRowsSearchFiles() || m_browser.GetSelection().AreSelectedRowsCassoFiles();
    std::wstring               partition;
    bool                       isPartition = m_partitions.TryGetTarget (partition);
    bool                       imageMenu   = false;
    Verb                       labelVerb   = Verb::Separator;



    if (m_browser.IsPartitionListLocation())
    {
        if (isPartition)
        {
            verbs.push_back (Verb::Open);

            //  A partition, of a card image or of a card in a reader, opens
            //  in the disk inspector's block mode.
            if (InspectorWindowSet::CanInspect (partition))
            {
                verbs.push_back (Verb::InspectDiskImage);
            }

            verbs.push_back (Verb::Separator);
            ActionsPartition::AddVerbs (!m_browser.IsWriteProtected(), verbs);
            verbs.push_back (Verb::Separator);
        }
    }
    else if (m_browser.IsImageLocation())
    {
        bool  writable = !m_browser.IsWriteProtected();

        m_browser.GetSelection().GetSelectedEntries (entries);

        //  A file opens in the program Windows has for it, from a copy, as
        //  Explorer opens a file inside a zip; a folder opens here.
        if (std::any_of (entries.begin(), entries.end(), [] (const FileEntry & entry) { return !entry.isDirectory; }))
        {
            verbs.push_back (Verb::Open);
        }

        if (!entries.empty())
        {
            verbs.push_back (Verb::Get);
            verbs.push_back (Verb::GetWithOptions);

            //  The clipboard row's Copy, as for a real file: the entries go on
            //  as the files a paste would write.
            verbs.push_back (Verb::Copy);

            //  Cut copies the same way, and the entries are deleted once a
            //  target pastes them.
            if (writable)
            {
                verbs.push_back (Verb::Cut);
                verbs.push_back (Verb::Delete);
            }
        }

        //  Rename takes the focused entry, so any selection offers it.
        if (!entries.empty() && writable)
        {
            verbs.push_back (Verb::Rename);
        }

        if (entries.size() == 1 && writable)
        {
            //  A boot file is found in the volume directory, so one in a
            //  subdirectory would never be run.
            if (!entries[0].isDirectory && !nested && (m_browser.GetVolumeKind() == VolumeKind::Dos33 || m_browser.GetVolumeKind() == VolumeKind::ProDos))
            {
                verbs.push_back (Verb::Boot);
            }
        }

        if (!entries.empty() && writable)
        {
            AddFileVerbs (entries, verbs);
        }

        verbs.push_back (Verb::Separator);

        if (writable)
        {
            verbs.push_back (Verb::Put);
        }

        //  On the list's background, Inspect opens the image whose contents
        //  are listed, at any depth (FR-073).
        if ((entries.empty() && InspectorWindowSet::CanInspect (location.path)) || TryGetWrappedImage (wrapped))
        {
            verbs.push_back (Verb::InspectDiskImage);
        }

        //  Formatting takes the whole disk, which is not what a subdirectory
        //  shows.
        if (!nested && writable && !isPartition)
        {
            verbs.push_back (Verb::Format);
        }

        if (!nested && writable && m_browser.GetVolumeKind() == VolumeKind::Pascal)
        {
            verbs.push_back (Verb::Krunch);
        }

        if (!nested && writable && !isPartition && TryGetVolumeLabelVerb (m_browser.GetVolumeKind(), labelVerb))
        {
            verbs.push_back (labelVerb);
        }

        if (isPartition)
        {
            verbs.push_back (Verb::Separator);
            ActionsPartition::AddVerbs (writable, verbs);
        }
    }
    else if (m_browser.IsAppleDriveLocation())
    {
        //  A linked Apple's drive: files copy out, in and about as an image's
        //  do. A write to a write-protected disk fails with the reason.
        m_browser.GetSelection().GetSelectedEntries (entries);

        if (!entries.empty())
        {
            verbs.push_back (Verb::Get);
            verbs.push_back (Verb::Cut);
            verbs.push_back (Verb::Copy);
            verbs.push_back (Verb::Delete);
            verbs.push_back (Verb::Rename);
            AddFileVerbs (entries, verbs);
        }

        verbs.push_back (Verb::Separator);
        verbs.push_back (Verb::Put);
    }
    else if (m_browser.GetSelection().AreSelectedRowsImages() && selected == 1)
    {
        AddImageVerbs (onDisk, verbs);
        imageMenu = true;
    }
    else if (m_browser.GetSelection().AreSelectedRowsImages() && CanInspectSelected())
    {
        verbs.push_back (Verb::InspectDiskImage);

        if (selected == 2)
        {
            verbs.push_back (Verb::CompareDiskImages);
        }

        verbs.push_back (Verb::Separator);
    }

    //  A real file opens in its own program, and anything real has the shell's
    //  own menu. A folder or an image opens here instead. A search's file has
    //  the menu it has in its own folder, as in File Explorer.
    if (!m_browser.IsImageLocation() && onDisk && selected > 0)
    {
        const CatalogRow &  row = m_browser.GetRows()[(size_t) m_browser.GetSelectedRows()[0]];

        //  A disk image opens here, and in another program through Open with,
        //  as File Explorer offers it.
        if (selected == 1 && !row.isDirectory && !row.isDiskImage)
        {
            verbs.push_back (Verb::Open);
            verbs.push_back (Verb::OpenWith);
        }
        else if (selected == 1 && row.isDiskImage && !imageMenu)
        {
            verbs.push_back (Verb::OpenWith);
        }

        if (selected == 1 && row.isArchive)
        {
            verbs.push_back (Verb::ExtractAll);
        }

        if (selected == 1 && row.isArchive && TryGetWrappedImage (wrapped))
        {
            verbs.push_back (Verb::InspectDiskImage);
        }
        else if (selected > 1)
        {
            //  Several open each on its own, as Explorer's Open does.
            verbs.push_back (Verb::Open);
        }

        verbs.push_back (Verb::Separator);
        verbs.push_back (Verb::Cut);
        verbs.push_back (Verb::Copy);

        //  Into the folder selected, as Explorer pastes into a folder row.
        if (selected == 1 && row.isDirectory)
        {
            verbs.push_back (Verb::Paste);
        }

        verbs.push_back (Verb::Delete);

        //  Rename takes the focused item, so any selection offers it.
        verbs.push_back (Verb::Rename);

        //  A single image's ShrinkIt disk is under Convert instead.
        if (location.kind == Location::Kind::HostFolder && !imageMenu)
        {
            verbs.push_back (Verb::MakeArchive);
        }

        //  The share sheet takes files, not folders.
        if (!row.isDirectory)
        {
            verbs.push_back (Verb::Share);
        }

        verbs.push_back (Verb::MoreOptions);
    }

    //  A file or folder on Home with a place on the disk, with File Explorer's
    //  Copy and Share along the menu's edge rather than the rest of a folder's.
    if (m_browser.IsHomeLocation() && selected == 1 && !m_browser.GetRows()[(size_t) m_browser.GetSelectedRows()[0]].hostPath.empty())
    {
        const CatalogRow &  row = m_browser.GetRows()[(size_t) m_browser.GetSelectedRows()[0]];

        if (!row.isDirectory && !row.isDiskImage)
        {
            verbs.push_back (Verb::Open);
            verbs.push_back (Verb::OpenWith);
        }

        verbs.push_back (Verb::Copy);

        if (!row.isDirectory)
        {
            verbs.push_back (Verb::Share);
        }

        verbs.push_back (Verb::MoreOptions);
    }

    //  The Casso node's images, and its stock and demo disks, copy out as
    //  files. A stock disk not downloaded yet is downloaded first.
    else if (location.kind == Location::Kind::Root && selected > 0
             && (location.path == TreeModel::kCassoRootId || location.path == TreeModel::kStockDisksId || location.path == TreeModel::kDemoDisksId))
    {
        verbs.push_back (Verb::Copy);
    }

    //  What the shell lists, such as the files inside a zip, copies, cuts and
    //  deletes through the shell, and has the shell's own menu; a match inside
    //  a disk image is the image's to act on.
    else if (location.kind == Location::Kind::ShellFolder && selected > 0 && !onDisk && !m_browser.GetSearchMatches().AreSelectedRowsSearchMatches())
    {
        verbs.push_back (Verb::Cut);
        verbs.push_back (Verb::Copy);
        verbs.push_back (Verb::Delete);
        verbs.push_back (Verb::MoreOptions);
    }

    //  Into the folder or disk image shown, or onto a linked Apple's drive,
    //  from its background or from the drive's row in its connection's list.
    if (selected == 0 && (m_browser.IsVolumeLocation() || (!m_browser.IsImageLocation() && (location.kind == Location::Kind::HostFolder || m_browser.IsAppleDriveLocation()))))
    {
        verbs.push_back (Verb::Paste);
    }
    else if (selected == 1 && BrowserRowPaths::TryGetRowLocation (m_browser.GetRowListing(), m_browser.GetSelectedRows()[0], rowLocation)
             && rowLocation.kind == Location::Kind::AppleDrive && rowLocation.innerPath.empty())
    {
        verbs.push_back (Verb::Paste);
    }

    //  New, from the background only, as in File Explorer: folders and disk
    //  images in a host folder, folders in a ProDOS image. A DOS 3.3 image has
    //  New disabled, which the window sets from the volume.
    if (!m_browser.IsImageLocation() && location.kind == Location::Kind::HostFolder && selected == 0)
    {
        verbs.push_back (Verb::NewFolder);
        verbs.push_back (Verb::NewDisk);
    }
    else if (m_browser.IsVolumeLocation() && selected == 0)
    {
        verbs.push_back (Verb::NewFolder);
    }

    //  The Recycle Bin's items go back or go for good, and the shell's menu
    //  has the rest; its background empties it.
    if (location.kind == Location::Kind::RecycleBin)
    {
        if (selected > 0)
        {
            verbs.push_back (Verb::Restore);
            verbs.push_back (Verb::Delete);
            verbs.push_back (Verb::MoreOptions);
        }
        else if (!m_browser.GetRows().empty())
        {
            verbs.push_back (Verb::EmptyRecycleBin);
        }
    }

    verbs.push_back (Verb::Refresh);
    RemoveExtraSeparators (verbs);

    return verbs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::AddImageVerbs
//
//  One disk image in a folder: Open and Casso's commands, then the commands
//  that make something from it or change it.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerActions::AddImageVerbs (bool onDisk, std::vector<Verb> & inOutVerbs) const
{
    std::vector<std::wstring>     imagePaths;
    std::vector<DiskImageFormat>  targets;
    bool                          one        = false;
    Verb                          labelVerb  = Verb::Separator;



    m_browser.GetSelection().GetSelectedHostPaths (imagePaths);
    one = imagePaths.size() == 1;

    if (one)
    {
        m_archiver.GetConvertTargets (imagePaths[0], targets);
    }

    inOutVerbs.push_back (Verb::Open);

    if (onDisk)
    {
        inOutVerbs.push_back (Verb::OpenWith);
    }

    inOutVerbs.push_back (Verb::OpenInNewCasso);
    inOutVerbs.push_back (Verb::InsertDrive1);
    inOutVerbs.push_back (Verb::InsertDrive2);

    if (CanInspectSelected())
    {
        inOutVerbs.push_back (Verb::InspectDiskImage);
    }

    //  The comparison opens in the disk inspector, so only an image it opens
    //  can be picked or compared.
    if (one && CanInspectSelected())
    {
        inOutVerbs.push_back (Verb::SelectForCompare);
    }

    if (one && CanInspectSelected() && CanCompareToPick (imagePaths[0]))
    {
        inOutVerbs.push_back (Verb::CompareToPick);
    }

    inOutVerbs.push_back (Verb::Separator);

    if (one && ActionsTape::CanMakeDiskRecording (imagePaths[0]))
    {
        inOutVerbs.push_back (Verb::ConvertToDiskAudio);
    }

    for (DiskImageFormat format : targets)
    {
        inOutVerbs.push_back (ActionsArchive::GetConvertVerb (format));
    }

    if (one && ActionsArchive::CanMakeShrinkItDisk (imagePaths[0]))
    {
        inOutVerbs.push_back (Verb::MakeShrinkItDisk);
    }

    inOutVerbs.push_back (Verb::ExtractFiles);

    if (IsTargetPascal())
    {
        inOutVerbs.push_back (Verb::Krunch);
    }

    if (one && TryGetVolumeLabelVerb (GetImageKind (imagePaths[0]), labelVerb))
    {
        inOutVerbs.push_back (labelVerb);
    }

    inOutVerbs.push_back (Verb::Format);
    inOutVerbs.push_back (Verb::Separator);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::CanCompareToPick
//
//  An image other than the one picked, once one is.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerActions::CanCompareToPick (const std::wstring & imagePath) const
{
    return !m_comparePick.empty() && !imagePath.empty() && _wcsicmp (m_comparePick.c_str(), imagePath.c_str()) != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::RemoveExtraSeparators
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerActions::RemoveExtraSeparators (std::vector<Verb> & inOutVerbs)
{
    std::vector<Verb>  kept;



    for (Verb verb : inOutVerbs)
    {
        bool  afterBreak = kept.empty() || kept.back() == Verb::Separator;

        if (verb == Verb::Separator && afterBreak)
        {
            continue;
        }

        kept.push_back (verb);
    }

    while (!kept.empty() && kept.back() == Verb::Separator)
    {
        kept.pop_back();
    }

    inOutVerbs = std::move (kept);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::CanInspectSelected
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerActions::CanInspectSelected() const
{
    std::vector<std::wstring>  paths;



    m_browser.GetSelection().GetSelectedHostPaths (paths);

    return !paths.empty() && std::all_of (paths.begin(), paths.end(), [] (const std::wstring & path) { return InspectorWindowSet::CanInspect (path); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::CanInspect
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerActions::CanInspect() const
{
    std::wstring  partition;
    std::wstring  wrapped;



    //  With no partition selected, the partitioned image is the target.
    if (m_browser.IsPartitionListLocation())
    {
        return m_partitions.TryGetTarget (partition) ? InspectorWindowSet::CanInspect (partition)
                                                     : m_browser.GetSelectedRows().empty() && InspectorWindowSet::CanInspect (m_browser.GetLocation().path);
    }

    if (TryGetWrappedImage (wrapped))
    {
        return true;
    }

    if (m_browser.IsImageLocation())
    {
        return InspectorWindowSet::CanInspect (m_browser.GetLocation().path);
    }

    return !m_browser.IsAppleDriveLocation() && m_browser.GetSelection().AreSelectedRowsImages() && CanInspectSelected();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::TryGetWrappedImage
//
//  The image in a .gz has the .gz's path. An image in a ZIP has the ZIP's
//  path, a bar and its path in the ZIP. Only a file with a disk image's
//  extension is opened to look.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerActions::TryGetWrappedImage (std::wstring & outPath) const
{
    Location                   location = m_browser.GetLocation();
    std::vector<std::wstring>  paths;
    std::wstring               archive  = m_browser.GetArchives().GetExtractTarget();
    std::wstring               lower    = archive;
    std::wstring               inner;
    std::wstring               candidate;
    const std::vector<int>   & selected = m_browser.GetSelectedRows();



    outPath.clear();
    std::transform (lower.begin(), lower.end(), lower.begin(), [] (wchar_t c) { return static_cast<wchar_t> (towlower (c)); });

    if (location.kind == Location::Kind::HostFolder)
    {
        m_browser.GetSelection().GetSelectedHostPaths (paths);

        if (paths.size() == 1 && WrappedImageFileIo::IsWrapped (TextEncoding::WideToUtf8 (paths[0])))
        {
            candidate = paths[0];
        }
    }
    else if (location.kind == Location::Kind::ShellFolder && lower.ends_with (L".gz") && selected.size() <= 1)
    {
        candidate = archive;
    }
    else if (location.kind == Location::Kind::ShellFolder && lower.ends_with (L".zip") && selected.size() == 1)
    {
        const CatalogRow &  row = m_browser.GetRows()[(size_t) selected[0]];

        inner = location.path.size() > archive.size() + 1 ? location.path.substr (archive.size() + 1) + L"/" : std::wstring();
        inner += row.name;
        std::replace (inner.begin(), inner.end(), L'\\', L'/');

        if (!row.isDirectory && (BlockImageFile::IsBlockExtension (TextEncoding::WideToUtf8 (row.name)) || InspectorWindowSet::HasTrackFormat (row.name)))
        {
            candidate = archive + L"|" + inner;
        }
    }

    if (!candidate.empty() && InspectorWindowSet::CanInspect (candidate))
    {
        outPath = candidate;
    }

    return !outPath.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::CanCompare
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerActions::CanCompare() const
{
    return !m_browser.IsImageLocation() && m_browser.GetSelectedRows().size() == 2 && CanInspect();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::AddFilesystemVerbs
//
//  Read as CP/M, on an image or a drive's disk that detection doesn't recognize,
//  and the way back once it's chosen.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerActions::AddFilesystemVerbs (std::vector<Verb> & inOutVerbs) const
{
    std::wstring  image = GetFormatTarget();



    if (m_browser.IsAppleDriveLocation())
    {
        m_appleDrive.AddFilesystemVerbs (inOutVerbs);
    }
    else if (!image.empty() && (m_browser.IsImageLocation() || m_browser.GetSelection().AreSelectedRowsImages()) && CanChooseFilesystem (image))
    {
        inOutVerbs.push_back ((m_browser.GetFilesystemChoices()->GetChoice (image) == VolumeKind::Unknown) ? Verb::ReadAsCpm : Verb::DetectFilesystem);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::CanChooseFilesystem
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerActions::CanChooseFilesystem (const std::wstring & image) const
{
    ImageFacts  * facts = nullptr;



    if (m_browser.GetFilesystemChoices() == nullptr)
    {
        return false;
    }

    facts = &GetImageFacts (image);

    if (!facts->checkedFormat)
    {
        facts->unrecognized  = m_browser.GetOperations().IsUnrecognized (TextEncoding::WideToNarrow (image));
        facts->checkedFormat = true;
    }

    return facts->unrecognized;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::ChooseImageFilesystem
//
//  The list and the tree read the image again with the new choice.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerActions::ChooseImageFilesystem (const std::wstring & image, VolumeKind kind)
{
    if (m_browser.GetFilesystemChoices() != nullptr)
    {
        m_browser.GetFilesystemChoices()->SetChoice (image, kind);
    }

    FinishWrite (image);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::GetEncoding
//
//  BASIC to a listing and text to text; everything else verbatim.
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::Encoding CassoExplorerActions::GetEncoding (const FileEntry & entry, VolumeKind kind)
{
    static constexpr Byte  kProDosInteger = 0xFA;
    bool                   isDos          = kind == VolumeKind::Dos33;



    if (kind == VolumeKind::Pascal)
    {
        return (entry.type == PascalVolume::kKindText) ? Encoding::Text : Encoding::Verbatim;
    }

    //  CP/M has no file types, so a .TXT name is text on the host, without its
    //  $1A end. Any other file keeps its bytes, since this is decided before they
    //  are read.
    if (kind == VolumeKind::Cpm)
    {
        return (entry.name.size() > 4 && _stricmp (entry.name.c_str() + (entry.name.size() - 4), ".TXT") == 0) ? Encoding::Text : Encoding::Verbatim;
    }

    if (isDos ?(entry.type == Dos33Volume::kTypeApplesoft || entry.type == Dos33Volume::kTypeInteger)
              : (entry.type == ProDosVolume::kTypeBasic || entry.type == kProDosInteger))
    {
        return Encoding::Basic;
    }

    if (entry.type == (isDos ? Dos33Volume::kTypeText : ProDosVolume::kTypeText))
    {
        return Encoding::Text;
    }

    return Encoding::Verbatim;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::GetLeafName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoExplorerActions::GetLeafName (const std::wstring & path)
{
    size_t  slash = path.find_last_of (L"\\/");



    return (slash == std::wstring::npos) ? path : path.substr (slash + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::MakeCatalogName
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoExplorerActions::MakeCatalogName (const std::wstring & hostName, VolumeKind kind)
{
    std::wstring  stem = GetLeafName (hostName);
    size_t        dot  = stem.rfind (L'.');



    //  A name on this system includes the suffix.
    if (dot != std::wstring::npos && dot > 0 && kind != VolumeKind::Pascal && kind != VolumeKind::Cpm)
    {
        stem = stem.substr (0, dot);
    }

    return SanitizeCatalogName (stem, kind);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::GetVolumeSystemName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoExplorerActions::GetVolumeSystemName (VolumeKind kind)
{
    return (kind == VolumeKind::Unknown) ? std::wstring (L"This file system") : TextEncoding::NarrowToWide (VolumeImage::GetSystemName (kind));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::FitEntryName
//
//  An entry's name going to another file system, cleaned by the target's rules
//  when either side is Apple Pascal or CP/M.
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoExplorerActions::FitEntryName (const std::string & name, VolumeKind source, VolumeKind target)
{
    bool  needsFit = source != target && (source == VolumeKind::Pascal || target == VolumeKind::Pascal || source == VolumeKind::Cpm || target == VolumeKind::Cpm);



    return needsFit ? SanitizeCatalogName (TextEncoding::NarrowToWide (name), target) : name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::SanitizeCatalogName
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoExplorerActions::SanitizeCatalogName (const std::wstring & stem, VolumeKind kind)
{
    static constexpr size_t  kDosMaxName    = 30;
    static constexpr size_t  kProDosMaxName = 15;
    std::string              name;



    if (kind == VolumeKind::Pascal)
    {
        return SanitizePascalName (stem);
    }

    if (kind == VolumeKind::Cpm)
    {
        return SanitizeCpmName (stem);
    }

    for (wchar_t ch : stem)
    {
        char  c = (ch >= 0x20 && ch < 0x7F) ? (char) ch : '.';

        if (c >= 'a' && c <= 'z')
        {
            c = (char) (c - 'a' + 'A');
        }

        if (kind == VolumeKind::ProDos && !((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.'))
        {
            c = '.';
        }

        if (kind == VolumeKind::Dos33 && c == ',')
        {
            c = '.';
        }

        name.push_back (c);
    }

    if (kind == VolumeKind::ProDos)
    {
        if (name.empty() || name[0] < 'A' || name[0] > 'Z')
        {
            name.insert (name.begin(), 'A');
        }

        name.resize ((std::min) (name.size(), kProDosMaxName));
    }
    else
    {
        if (name.empty())
        {
            name = "FILE";
        }

        name.resize ((std::min) (name.size(), kDosMaxName));
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::SanitizePascalName
//
//  Upper case, with a period for each character Pascal doesn't allow. A name
//  too long is shortened ahead of its suffix.
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoExplorerActions::SanitizePascalName (const std::wstring & stem)
{
    static constexpr size_t  kMaxName   = 15;
    static constexpr size_t  kMaxSuffix = 5;
    std::string              name;
    std::string              suffix;
    size_t                   dot        = 0;



    for (wchar_t ch : stem)
    {
        char  c = (ch > 0x20 && ch < 0x7F) ? (char) toupper ((int) ch) : '.';

        name.push_back (strchr ("$=?,:[]", c) != nullptr ? '.' : c);
    }

    if (name.empty())
    {
        name = "FILE";
    }

    if (name.size() > kMaxName)
    {
        dot    = name.rfind ('.');
        suffix = (dot != std::string::npos && name.size() - dot <= kMaxSuffix) ? name.substr (dot) : std::string();
        name   = name.substr (0, kMaxName - suffix.size()) + suffix;
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::SanitizeCpmName
//
//  Upper case 8.3, split at the last period, leaving out each character CP/M
//  doesn't allow.
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoExplorerActions::SanitizeCpmName (const std::wstring & stem)
{
    static constexpr size_t  kMaxBase = 8;
    static constexpr size_t  kMaxType = 3;
    size_t                   dot      = stem.rfind (L'.');
    std::string              base;
    std::string              type;



    for (size_t i = 0; i < stem.size(); i++)
    {
        wchar_t  ch = stem[i];

        if (i != dot && ch > 0x20 && ch < 0x7F && strchr ("<>.,;:=?*[]", (char) ch) == nullptr)
        {
            ((dot != std::wstring::npos && i > dot) ? type : base).push_back ((char) toupper ((int) ch));
        }
    }

    base = base.empty() ? std::string ("FILE") : base.substr (0, kMaxBase);
    type = type.substr (0, kMaxType);

    return type.empty() ? base : base + "." + type;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::AdaptPlanToVolume
//
//  A plan made in terms of DOS 3.3 and ProDOS, for a system with no load
//  addresses or BASIC. A file's type maps across, and text gets Pascal's suffix.
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::PutPlan CassoExplorerActions::AdaptPlanToVolume (PutPlan plan, VolumeKind kind)
{
    if (kind != VolumeKind::Pascal && kind != VolumeKind::Cpm)
    {
        return plan;
    }

    if (plan.usePayload && plan.importFormat == FileFormat::None)
    {
        plan.payload.type           = (kind == VolumeKind::Pascal) ? HostFileNaming::MapProDosToPascalKind (plan.payload.type) : (Byte) 0;
        plan.payload.hasAuxType     = false;
        plan.payload.hasLoadAddress = false;
        plan.refusal.clear();
    }

    plan.typeName.clear();
    plan.hasLoadAddress = false;
    plan.guessedAddress = false;

    if (plan.encoding == Encoding::Basic)
    {
        plan.encoding = Encoding::Verbatim;
    }

    if (kind == VolumeKind::Pascal && plan.encoding == Encoding::Text)
    {
        plan.catalogName = HostFileNaming::MakePascalTextName (plan.catalogName);
    }

    return plan;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::SetTypedPayload
//
//  A file whose type is known goes in as a payload of that type, mapped to
//  DOS 3.3's when the image is one; on a binary file the aux type is the
//  load address.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerActions::SetTypedPayload (PutPlan & plan, const std::vector<Byte> & bytes, Byte type, bool hasAux, Word aux, bool isDos)
{
    Byte  dosType = 0;



    plan.usePayload    = true;
    plan.payload.bytes = bytes;
    plan.payload.type  = type;

    if (isDos && !HostFileNaming::TryMapProDosToDos33 (type, dosType))
    {
        plan.refusal = L"DOS 3.3 has no file type matching this file's ProDOS type.";
        return;
    }

    if (isDos)
    {
        plan.payload.type = dosType;
    }

    if (hasAux)
    {
        plan.payload.hasAuxType     = !isDos;
        plan.payload.auxType        = aux;
        plan.payload.hasLoadAddress = plan.payload.type == (isDos ? Dos33Volume::kTypeBinary : ProDosVolume::kTypeBinary);
        plan.payload.loadAddress    = aux;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::PlanForced
//
//  The conversion a right-drag's menu chose, in place of the rule the
//  content would follow. A binary still asks for its load address, since
//  nothing in the file records one.
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::PutPlan CassoExplorerActions::PlanForced (const std::wstring & hostName, const std::vector<Byte> & bytes, VolumeKind kind, Conversion conversion)
{
    return AdaptPlanToVolume (PlanForcedConversion (hostName, bytes, kind, conversion), kind);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::PlanForcedConversion
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::PutPlan CassoExplorerActions::PlanForcedConversion (const std::wstring & hostName, const std::vector<Byte> & bytes, VolumeKind kind, Conversion conversion)
{
    PutPlan                  plan;
    ParsedHostName           parsed;
    Word                     suggested = 0;
    ContentSniffer::Verdict  verdict   = ContentSniffer::Classify (std::span<const Byte> (bytes.data(), bytes.size()), suggested);
    bool                     isImport  = conversion == Conversion::PascalText || conversion == Conversion::MerlinSource;



    IGNORE_RETURN_VALUE (verdict, ContentSniffer::Verdict::Binary);

    plan.catalogName = MakeCatalogName (hostName, kind);

    //  An import of a file that has a conversion's name goes in under the
    //  name the conversion was made from.
    if (isImport && HostFileNaming::Parse (GetLeafName (hostName), parsed) && parsed.converted != ParsedHostName::ConvertedKind::None)
    {
        plan.catalogName = SanitizeCatalogName (TextEncoding::NarrowToWide (parsed.catalogName), kind);
    }

    switch (conversion)
    {
        case Conversion::PascalText:
            PlanImport (plan, FileFormat::PascalText, bytes, kind);
            break;

        case Conversion::MerlinSource:
            PlanImport (plan, FileFormat::Merlin, bytes, kind);
            break;

        case Conversion::Text:
            plan.encoding = Encoding::Text;
            break;

        case Conversion::Applesoft:
            plan.encoding = Encoding::Basic;
            break;

        default:
            plan.encoding       = Encoding::Verbatim;
            plan.typeName       = "B";
            plan.hasLoadAddress = true;
            plan.loadAddress    = suggested;
            plan.guessedAddress = true;
            break;
    }

    return plan;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::DescribeDrop
//
//  A file whose name or container records its type says what it is, and a
//  name promising a conversion says which; only a file that records nothing
//  leaves the choice open. A drop of several is determined when every one of
//  them is.
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::DropKind CassoExplorerActions::DescribeDrop (const std::vector<std::wstring> & hostPaths, VolumeKind kind)
{
    DropKind  outcome;



    for (const std::wstring & hostPath : hostPaths)
    {
        std::string        content;
        std::vector<Byte>  bytes;
        PutPlan            plan;
        HRESULT            hr    = S_OK;
        std::wstring       label;

        if (m_copier.IsHostFolder (hostPath))
        {
            label = L"the files it contains";
        }
        else
        {
            hr = m_fs.ReadAllText (hostPath, content);

            if (FAILED (hr))
            {
                return DropKind();
            }

            bytes.assign (content.begin(), content.end());
            plan  = PlanPut (hostPath, bytes, kind);
            label = DescribePlan (plan, kind);
        }

        if (label.empty())
        {
            return DropKind();
        }

        //  Several files agree only when they describe themselves the same
        //  way; otherwise the menu offers the conversions instead.
        if (outcome.determined && outcome.label != label)
        {
            return DropKind();
        }

        outcome.determined = true;
        outcome.label      = label;
    }

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::DescribePlan
//
//  What a plan says the file is, for a menu row: the type a payload holds
//  with its address, or the conversion a name promised. Empty when the
//  content rule did the deciding, which is a guess and not a description.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoExplorerActions::DescribePlan (const PutPlan & plan, VolumeKind kind)
{
    wchar_t  address[16] = {};



    if (!plan.namedItself)
    {
        return std::wstring();
    }

    if (plan.importFormat == FileFormat::Merlin)
    {
        return L"Merlin source";
    }

    if (plan.importFormat == FileFormat::PascalText)
    {
        return L"Pascal text";
    }

    if (plan.usePayload)
    {
        swprintf_s (address, L" $%04X", (unsigned) plan.payload.auxType);

        return CatalogModel::GetTypeText (plan.payload.type, kind) + (plan.payload.hasLoadAddress ? address : L"");
    }

    if (plan.encoding == Encoding::Basic)
    {
        return L"Applesoft BASIC";
    }

    if (plan.encoding == Encoding::Text)
    {
        return L"text";
    }

    return std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::PlanAppleSingle
//
//  The data fork, with the ProDOS type and aux type stored in the container,
//  and no dialog. A container without them has a binary file, at the address
//  a binary put would suggest.
//
//  The real name is used, except for an .as file renamed on the PC: that one
//  goes in under its new name, unless the real name was set in the properties
//  dialog. A container with another name, such as a download, goes in under
//  its real name.
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::PutPlan CassoExplorerActions::PlanAppleSingle (const std::wstring & hostName, const AppleSingleFile & file, VolumeKind kind)
{
    PutPlan       plan;
    std::wstring  name  = TextEncoding::NarrowToWide (file.realName);
    bool          isDos = kind == VolumeKind::Dos33;
    Word          load  = (file.data.size() == 8192) ? 0x2000 : 0x0803;
    std::wstring  stem  = std::filesystem::path (GetLeafName (hostName)).stem().wstring();
    bool          same  = true;
    bool          legal = false;
    bool          isAs  = _wcsicmp (std::filesystem::path (hostName).extension().wstring().c_str(), L".as") == 0;



    if (isAs)
    {
        same = _wcsicmp (HostFileNaming::MakeHostLegal (file.realName, legal).c_str(), stem.c_str()) == 0;
    }

    if (name.empty() || (!same && !file.nameSetByUser))
    {
        name = stem;
    }

    plan.catalogName = SanitizeCatalogName (name, kind);
    plan.namedItself = true;

    if (file.hasProDosInfo)
    {
        SetTypedPayload (plan, file.data, (Byte) file.fileType, true, (Word) file.auxType, isDos);
    }
    else
    {
        SetTypedPayload (plan, file.data, ProDosVolume::kTypeBinary, true, load, isDos);
    }

    plan.payload.resourceFork    = file.resourceFork;
    plan.payload.finderInfo      = file.finderInfo;
    plan.payload.hasResourceFork = file.hasResourceFork;

    return plan;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::PlanPut
//
//  The suffix decides first, since it says what the file was; the content
//  decides only for a file that says nothing. A binary with no suffix has no
//  recorded address, so it takes the sniffer's suggestion and says so.
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::PutPlan CassoExplorerActions::PlanPut (const std::wstring & hostName, const std::vector<Byte> & bytes, VolumeKind kind)
{
    return AdaptPlanToVolume (PlanPutByContent (hostName, bytes, kind), kind);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::PlanPutByContent
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::PutPlan CassoExplorerActions::PlanPutByContent (const std::wstring & hostName, const std::vector<Byte> & bytes, VolumeKind kind)
{
    PutPlan                  plan;
    ParsedHostName           parsed;
    bool                     isDos     = kind == VolumeKind::Dos33;
    ContentSniffer::Verdict  verdict   = ContentSniffer::Verdict::Binary;
    Word                     suggested = 0;
    AppleSingleFile          single;
    std::string              error;
    HRESULT                  hr        = S_OK;



    //  An AppleSingle container says what it holds, so it goes in as that
    //  file whatever it is called.
    if (AppleSingleCodec::IsAppleSingle (std::span<const Byte> (bytes.data(), bytes.size())))
    {
        hr = AppleSingleCodec::Decode (std::span<const Byte> (bytes.data(), bytes.size()), single, error);

        if (SUCCEEDED (hr))
        {
            return PlanAppleSingle (hostName, single, kind);
        }
    }

    if (HostFileNaming::Parse (GetLeafName (hostName), parsed))
    {
        plan.catalogName = SanitizeCatalogName (TextEncoding::NarrowToWide (parsed.catalogName), kind);

        if (parsed.converted == ParsedHostName::ConvertedKind::ApplesoftListing)
        {
            plan.encoding    = Encoding::Basic;
            plan.namedItself = true;
            return plan;
        }

        if (parsed.converted == ParsedHostName::ConvertedKind::Format && FileFormatTable::GetImportBySuffix (GetLeafName (hostName)) != FileFormat::None)
        {
            PlanImport (plan, parsed.format, bytes, kind);
            plan.namedItself = true;
            return plan;
        }

        //  A conversion with no way back, such as a picture's PNG, is a host
        //  file like any other.
        if (parsed.converted == ParsedHostName::ConvertedKind::Format)
        {
            plan.catalogName = MakeCatalogName (hostName, kind);
        }
        else if (parsed.converted != ParsedHostName::ConvertedKind::None)
        {
            plan.encoding    = Encoding::Text;
            plan.namedItself = true;
            return plan;
        }

        if (parsed.hasType)
        {
            SetTypedPayload (plan, bytes, parsed.type, parsed.hasAux, parsed.aux, isDos);
            plan.namedItself = true;
            return plan;
        }
    }
    else
    {
        plan.catalogName = MakeCatalogName (hostName, kind);
    }

    //  A disk image is data, not a program, so it goes in as a binary file
    //  at address zero, with no load address prompt.
    if (HostFolderReader::IsSupportedImage (GetLeafName (hostName)))
    {
        SetTypedPayload (plan, bytes, ProDosVolume::kTypeBinary, true, 0, isDos);
        return plan;
    }

    verdict = ContentSniffer::Classify (std::span<const Byte> (bytes.data(), bytes.size()), suggested);

    switch (verdict)
    {
        case ContentSniffer::Verdict::Applesoft:
            plan.encoding = Encoding::Basic;
            break;

        case ContentSniffer::Verdict::Text:
            plan.encoding = Encoding::Text;
            break;

        default:
            plan.encoding       = Encoding::Verbatim;
            plan.typeName       = "B";
            plan.hasLoadAddress = true;
            plan.loadAddress    = suggested;
            plan.guessedAddress = true;
            break;
    }

    return plan;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::PlanImport
//
//  A host file through the import of a row of the file format table, as the
//  payload and under the catalog name that format has on the volume. On a
//  file system the format isn't written to, the file goes in as text.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerActions::PlanImport (PutPlan & inOutPlan, FileFormat format, const std::vector<Byte> & bytes, VolumeKind kind)
{
    HRESULT       hr    = S_OK;
    std::wstring  error;



    if (!HostFileNaming::CanImport (format, kind))
    {
        inOutPlan.encoding = Encoding::Text;
        return;
    }

    inOutPlan.catalogName  = SanitizeCatalogName (TextEncoding::NarrowToWide (HostFileNaming::MakeImportName (inOutPlan.catalogName, format, kind)), kind);
    inOutPlan.usePayload   = true;
    inOutPlan.importFormat = format;

    hr = FileFormatTable::Import (format, kind, std::span<const Byte> (bytes.data(), bytes.size()), inOutPlan.payload, error);

    if (FAILED (hr))
    {
        inOutPlan.refusal = error.empty() ? std::wstring (L"The file could not be converted.") : error;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::Append
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerActions::Append (Outcome & inOutOutcome, const DiskOperations::Result & result)
{
    if (!result.message.empty())
    {
        if (!inOutOutcome.message.empty())
        {
            inOutOutcome.message += L"\n";
        }

        inOutOutcome.message += DiskMessageText::ShortenPaths (DiskMessageText::MakeFileSentences (DiskMessageText::MakeSentences (TextEncoding::NarrowToWide (result.message))));
    }

    if (!result.Succeeded())
    {
        inOutOutcome.hr = result.hr;
    }
    else
    {
        inOutOutcome.written++;
    }

    //  The runner finished but complained, as a get from a disk with sectors
    //  it could not decode does: the complaint is shown as a warning.
    if (result.Succeeded() && result.exitStatus == DiskCommandResult::kWithComplaints && !result.message.empty())
    {
        ActionsCopy::AppendWarning (inOutOutcome, DiskMessageText::ShortenPaths (DiskMessageText::MakeFileSentences (DiskMessageText::MakeSentences (TextEncoding::NarrowToWide (result.message)))));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::FinishWrite
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerActions::FinishWrite (const std::wstring & imagePath)
{
    HRESULT  hr = S_OK;



    m_browser.GetBrowserModel().InvalidateCatalog (imagePath);
    m_imageFacts.erase (imagePath);
    hr = m_browser.Refresh();
    IGNORE_RETURN_VALUE (hr, S_OK);

    if (m_onWritten)
    {
        m_onWritten (imagePath);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::GetSelected
//
//  Directories are skipped: a directory copies out through a drag, which
//  walks it. A file of the same name in the folder is replaced or skipped,
//  or the copy gets a numbered name, by the choice `collision` returns. A
//  raw copy has each file's bytes as they are on the volume, under its raw
//  name. A hex dump is written as text in any host file style. `scope`
//  selects the files written under the naming style.
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::Outcome CassoExplorerActions::GetSelected (const std::wstring & hostFolder, HostFileNaming::Style style, const CollisionFn & collision, CopyForm form, NamingScope scope)
{
    Outcome                     outcome;
    std::vector<FileEntry>      entries;
    std::vector<std::wstring>   hostNames;
    std::vector<FileFormat>     formats;
    std::vector<DecodeOptions>  options;
    std::vector<Encoding>       encodings;
    std::vector<bool>           wrapped;
    std::string                 image     = TextEncoding::WideToNarrow (m_browser.GetLocation().path);
    VolumeKind                  kind      = m_browser.GetVolumeKind();
    bool                        raw       = form == CopyForm::Raw;
    bool                        hexDump   = form == CopyForm::HexDump;
    bool                        converted = false;
    bool                        named     = false;
    int                         index     = 0;
    int                         count     = 0;
    size_t                      i         = 0;



    if (m_browser.IsAppleDriveLocation())
    {
        return m_appleDrive.GetFromAppleDrive (hostFolder, style, collision);
    }

    if (scope == NamingScope::ByStyle)
    {
        scope = (style == HostFileNaming::Style::AppleSingle) ? NamingScope::All : NamingScope::Unconverted;
    }

    //  All files under the naming style are copied unconverted, as a raw copy
    //  is. A hex dump converts every file.
    raw = raw || (scope == NamingScope::All && !hexDump);

    m_browser.GetSelection().GetSelectedEntries (entries);

    for (const FileEntry & entry : entries)
    {
        std::string  entryPath = BrowserRowPaths::GetEntryPath (m_browser.GetLocation(), entry);

        options.push_back (m_browser.GetPreviewer().GetViewState().GetDecodeOptions (m_browser.GetLocation().path, entryPath));
        options.back().hexDump = hexDump;

        formats.push_back (raw ? FileFormat::None : CopyOutConversion::Find (m_browser.GetOperations(), image, entryPath, entry, kind, options.back()));
        hostNames.push_back (entry.isDirectory ? std::wstring() : DragPayload::GetHostName (entry, kind, HostFileNaming::Style::Descriptive, converted, formats.back(), raw));
        encodings.push_back (GetEncoding (entry, kind));
        wrapped.push_back (false);

        if (entry.isDirectory)
        {
            continue;
        }

        //  A file that isn't converted has a plain name, or one in the naming
        //  style, in which an AppleSingle file holds it whole.
        if (converted)
        {
            BasicListingOutput::RenameForOptions (hostNames.back(), options.back());
        }
        else if (scope == NamingScope::None && !raw)
        {
            hostNames.back() = HostFileNaming::MakeHostLegal (entry.name, named);
            encodings.back() = Encoding::Verbatim;
        }
        else
        {
            hostNames.back() = DragPayload::GetHostName (entry, kind, style, named, FileFormat::None, true);
            encodings.back() = Encoding::Verbatim;
            wrapped.back()   = style == HostFileNaming::Style::AppleSingle;
        }
    }

    count = m_copier.CountCollisions (hostFolder, hostNames);

    for (const FileEntry & entry : entries)
    {
        size_t        at       = i++;
        std::wstring  hostPath;

        if (entry.isDirectory)
        {
            continue;
        }

        hostPath = m_copier.ResolveCopyOutPath (hostFolder, hostNames[at], collision, index, count);

        if (hostPath.empty())
        {
            outcome.skipped = true;
            continue;
        }

        if (wrapped[at])
        {
            m_appleDrive.GetAppleSingle (image, entry, hostPath, outcome);
            continue;
        }

        Append (outcome, CopyOutConversion::GetToFile (m_browser.GetOperations(), m_fs, options[at], image, BrowserRowPaths::GetEntryPath (m_browser.GetLocation(), entry),
                                                       entry, kind, formats[at], encodings[at], hostPath));
    }

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::FindCopyOptionRows
//
//  Each selected file is read for its format. A folder doesn't add a row.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerActions::FindCopyOptionRows (std::vector<CopyOptionRows::Row> & outRows)
{
    std::vector<FileEntry>  entries;
    std::string             image   = TextEncoding::WideToNarrow (m_browser.GetLocation().path);
    VolumeKind              kind    = m_browser.GetVolumeKind();
    FileFormat              format  = FileFormat::None;



    outRows.clear();
    m_browser.GetSelection().GetSelectedEntries (entries);

    for (const FileEntry & entry : entries)
    {
        if (entry.isDirectory)
        {
            continue;
        }

        format = CopyOutConversion::Find (m_browser.GetOperations(), image, BrowserRowPaths::GetEntryPath (m_browser.GetLocation(), entry), entry, kind);

        CopyOptionRows::Add (format, GetEncoding (entry, kind), PreviewDecoder::IsExecutableType (entry.type, kind), outRows);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::MakeUnusedName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoExplorerActions::MakeUnusedName (const std::wstring & base, const std::vector<std::wstring> & taken, bool host)
{
    std::wstring  candidate = base;
    int           n         = 1;



    for (;;)
    {
        bool  inUse = false;

        for (const std::wstring & name : taken)
        {
            inUse = inUse || _wcsicmp (name.c_str(), candidate.c_str()) == 0;
        }

        if (!inUse)
        {
            return candidate;
        }

        n++;

        if (host)
        {
            candidate = std::format (L"{} ({})", base, n);
        }
        else
        {
            std::wstring  suffix = std::format (L".{}", n);

            candidate = base.substr (0, kProDosNameMax - suffix.size()) + suffix;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::MakeFreeEntryName
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoExplorerActions::MakeFreeEntryName (const std::string & desired, const std::vector<std::string> & taken, VolumeKind kind, bool copy)
{
    bool         proDos    = kind != VolumeKind::Dos33;
    size_t       maxLength = proDos ? kProDosNameMax : kDos33NameMax;
    size_t       dot       = desired.rfind ('.');
    std::string  base      = desired;
    std::string  candidate;
    int          n         = 1;



    auto  isTaken = [&taken] (const std::string & name)
    {
        return std::any_of (taken.begin(), taken.end(), [&name] (const std::string & one) { return _stricmp (one.c_str(), name.c_str()) == 0; });
    };

    if (!isTaken (desired))
    {
        return desired;
    }

    //  CP/M's 8.3: the number goes on the part before the period.
    if (kind == VolumeKind::Cpm)
    {
        std::string  stem   = desired.substr (0, dot);
        std::string  suffix = (dot == std::string::npos) ? std::string() : desired.substr (dot);

        do
        {
            std::string  digits = std::to_string (++n);

            candidate = stem.substr (0, (std::min) (stem.size(), kCpmBaseMax - digits.size())) + digits + suffix;
        } while (isTaken (candidate));

        return candidate;
    }

    if (copy)
    {
        std::string  suffix = proDos ? ".COPY" : " - COPY";

        base = desired.substr (0, (std::min) (desired.size(), maxLength - suffix.size())) + suffix;
    }

    candidate = base;

    while (isTaken (candidate))
    {
        std::string  suffix = proDos ? std::format (".{}", ++n) : std::format (" ({})", ++n);

        candidate = base.substr (0, (std::min) (base.size(), maxLength - suffix.size())) + suffix;
    }

    return candidate;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::GetEntryNames
//
//  The names already in an image's directory, which an entry going in must
//  not take; none when the directory cannot be listed.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> CassoExplorerActions::GetEntryNames (const std::string & image, const std::string & directory) const
{
    std::vector<std::string>  names;
    VolumeListing             listing;
    VolumeKind                kind = VolumeKind::Unknown;



    if (m_browser.GetOperations().List (image, directory, listing, kind).Succeeded())
    {
        for (const FileEntry & entry : listing.entries)
        {
            names.push_back (entry.name);
        }
    }

    return names;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::GetNewFolderName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoExplorerActions::GetNewFolderName() const
{
    std::vector<std::wstring>  taken;
    bool                       host = !m_browser.IsVolumeLocation();



    for (const CatalogRow & row : m_browser.GetRows())
    {
        taken.push_back (row.name);
    }

    return MakeUnusedName (host ? kHostFolderBase : kProDosFolderBase, taken, host);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::DeleteSelected
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::Outcome CassoExplorerActions::DeleteSelected (bool isUnlocking)
{
    Outcome                 outcome;
    std::vector<FileEntry>  entries;
    std::wstring            imagePath = m_browser.GetLocation().path;



    if (m_browser.IsAppleDriveLocation())
    {
        return m_appleDrive.DeleteOnAppleDrive();
    }

    m_browser.GetSelection().GetSelectedEntries (entries);

    //  Last in the catalog first: deleting an entry moves the ones after it
    //  up, so an earlier entry's index is good until it is deleted. A DOS 3.3
    //  disk can have several entries with one name and different indexes.
    std::ranges::stable_sort (entries, [] (const FileEntry & a, const FileEntry & b) { return a.catalogIndex > b.catalogIndex; });

    for (const FileEntry & entry : entries)
    {
        std::string  image = TextEncoding::WideToNarrow (imagePath);

        //  A directory goes with everything below it, through the plan the
        //  window has already shown and been answered on. A file goes by name.
        if (entry.isDirectory)
        {
            Append (outcome, m_browser.GetOperations().Rmdir (image, BrowserRowPaths::GetEntryPath (m_browser.GetLocation(), entry), true));
        }
        else
        {
            if (isUnlocking && entry.isLocked)
            {
                Append (outcome, m_browser.GetOperations().SetAttributes (image, BrowserRowPaths::GetEntryPath (m_browser.GetLocation(), entry), MakeLockAttributes (entry, false), entry.catalogIndex));
            }

            Append (outcome, m_browser.GetOperations().Delete (image, BrowserRowPaths::GetEntryPath (m_browser.GetLocation(), entry), entry.catalogIndex));
        }
    }

    if (outcome.written > 0)
    {
        FinishWrite (imagePath);
    }

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::DeleteEntries
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::Outcome CassoExplorerActions::DeleteEntries (const std::string & image, const std::vector<std::string> & catalogPaths)
{
    Outcome        outcome;
    VolumeListing  listing;
    VolumeKind     kind = VolumeKind::Unknown;



    for (const std::string & path : catalogPaths)
    {
        //  Not forced: a move has no confirmation for a locked entry, so a locked
        //  one stays where it was, and the failure is reported.
        if (m_browser.GetOperations().List (image, path, listing, kind).Succeeded())
        {
            Append (outcome, m_browser.GetOperations().Rmdir (image, path, false));
        }
        else
        {
            Append (outcome, m_browser.GetOperations().Delete (image, path));
        }
    }

    if (outcome.written > 0)
    {
        FinishWrite (TextEncoding::NarrowToWide (image));
    }

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::DescribeDeletePlan
//
//  A DIRECTORY'S EXTENT IS THE ONE THING THE WINDOW CANNOT SHOW BY ITSELF. The
//  list shows a row; what goes with it may be hundreds of entries in
//  directories below. So the lines a confirmation needs are built here, from
//  the same plan the removal applies.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> CassoExplorerActions::DescribeDeletePlan() const
{
    std::vector<std::wstring>  lines;
    std::vector<FileEntry>     entries;
    std::wstring               imagePath = m_browser.GetLocation().path;
    uint32_t                   blocks    = 0;
    size_t                     rows      = 0;



    m_browser.GetSelection().GetSelectedEntries (entries);

    for (const FileEntry & entry : entries)
    {
        DirectoryRemovalPlan    plan;
        DiskOperations::Result  built;

        if (!entry.isDirectory)
        {
            continue;
        }

        built = m_browser.GetOperations().BuildRemovalPlan (TextEncoding::WideToNarrow (imagePath),
                                                            BrowserRowPaths::GetEntryPath (m_browser.GetLocation(), entry), plan);

        if (!built.Succeeded())
        {
            continue;
        }

        for (const DirectoryRemovalEntry & listed : plan.entries)
        {
            lines.push_back (TextEncoding::NarrowToWide (listed.path)
                             + (listed.isLocked ? L"   (locked)" : L""));
        }

        blocks += plan.blocksFreed;
        rows   += plan.entries.size();
    }

    if (!lines.empty())
    {
        lines.push_back (std::format (L"{} entries, {} blocks", rows, blocks));
    }

    return lines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::CreateFolder
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::Outcome CassoExplorerActions::CreateFolder (const std::wstring & name)
{
    Outcome       outcome;
    Location      location  = m_browser.GetLocation();
    std::wstring  imagePath = location.path;
    std::string   inner     = location.innerPath;
    std::string   leaf      = TextEncoding::WideToNarrow (name);



    if (!leaf.empty() && m_browser.IsAppleDriveLocation())
    {
        return m_appleDrive.CreateFolderOnAppleDrive (leaf);
    }

    if (leaf.empty() || !m_browser.IsImageLocation())
    {
        outcome.hr      = E_INVALIDARG;
        outcome.message = L"Open a ProDOS disk image to make a folder on it.";

        return outcome;
    }

    Append (outcome, m_browser.GetOperations().Mkdir (TextEncoding::WideToNarrow (imagePath),
                                                      inner.empty() ? leaf : inner + "/" + leaf));

    if (outcome.written > 0)
    {
        FinishWrite (imagePath);
    }

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::BootSelected
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::Outcome CassoExplorerActions::BootSelected()
{
    Outcome                 outcome;
    std::vector<FileEntry>  entries;
    std::wstring            imagePath = m_browser.GetLocation().path;



    m_browser.GetSelection().GetSelectedEntries (entries);

    if (entries.size() != 1)
    {
        outcome.hr = E_INVALIDARG;
        return outcome;
    }

    Append (outcome, m_browser.GetOperations().Boot (TextEncoding::WideToNarrow (imagePath), entries[0].name, entries[0].catalogIndex));

    if (outcome.written > 0)
    {
        FinishWrite (imagePath);
    }

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::RenameSelected
//
//  The name is taken as typed, uppercased, and the file system's rules are
//  left to the volume, which refuses what it cannot hold.
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::Outcome CassoExplorerActions::RenameSelected (const std::wstring & newName)
{
    Outcome                 outcome;
    std::vector<FileEntry>  entries;
    std::wstring            imagePath = m_browser.GetLocation().path;
    std::string             target    = TextEncoding::WideToNarrow (newName);



    m_browser.GetSelection().GetSelectedEntries (entries);

    if (entries.size() != 1 || target.empty())
    {
        outcome.hr = E_INVALIDARG;
        return outcome;
    }

    for (char & c : target)
    {
        if (c >= 'a' && c <= 'z')
        {
            c = (char) (c - 'a' + 'A');
        }
    }

    if (m_browser.IsAppleDriveLocation())
    {
        return m_appleDrive.RenameOnAppleDrive (target);
    }

    Append (outcome, m_browser.GetOperations().Rename (TextEncoding::WideToNarrow (imagePath), BrowserRowPaths::GetEntryPath (m_browser.GetLocation(), entries[0]), target,
                                                       entries[0].catalogIndex));

    if (outcome.written > 0)
    {
        FinishWrite (imagePath);
    }

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::AddFileVerbs
//
//  Lock when an entry is unlocked, Unlock when one is locked, Convert to for
//  a selection with a BASIC program or text file in it, and Convert to tape
//  audio for BASIC programs and binaries on an image.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerActions::AddFileVerbs (const std::vector<FileEntry> & entries, std::vector<Verb> & inOutVerbs) const
{
    if (std::any_of (entries.begin(), entries.end(), [] (const FileEntry & entry) { return !entry.isLocked; }))
    {
        inOutVerbs.push_back (Verb::Lock);
    }

    if (std::any_of (entries.begin(), entries.end(), [] (const FileEntry & entry) { return entry.isLocked; }))
    {
        inOutVerbs.push_back (Verb::Unlock);
    }

    if (std::any_of (entries.begin(), entries.end(), [this] (const FileEntry & entry)
        {
            return !entry.isDirectory && BasicConversion::GetKind (m_browser.GetVolumeKind(), entry.type) != BasicConversion::Kind::None;
        }))
    {
        inOutVerbs.push_back (Verb::ConvertTo);
    }

    if (!m_browser.IsAppleDriveLocation() && ActionsTape::CanMakeRecording (m_browser.GetVolumeKind(), entries))
    {
        inOutVerbs.push_back (Verb::ConvertToTapeAudio);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::MakeLockAttributes
//
////////////////////////////////////////////////////////////////////////////////

FileAttributes CassoExplorerActions::MakeLockAttributes (const FileEntry & entry, bool locked)
{
    static constexpr Byte  kLockBits = 0x80 | 0x40 | FilePayload::kAccessWriteEnable;   // destroy, rename and write
    FileAttributes         attributes;
    Byte                   access    = entry.hasAccess ? entry.access : (entry.isLocked ? FilePayload::kAccessLocked : FilePayload::kAccessUnlocked);



    attributes.access    = locked ? (Byte) (access & ~kLockBits) : (Byte) (access | FilePayload::kAccessUnlocked);
    attributes.hasAccess = true;

    return attributes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::SetLockedSelected
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::Outcome CassoExplorerActions::SetLockedSelected (bool locked)
{
    Outcome                 outcome;
    std::vector<FileEntry>  entries;
    std::wstring            imagePath = m_browser.GetLocation().path;
    std::string             image     = TextEncoding::WideToNarrow (imagePath);



    if (m_browser.IsAppleDriveLocation())
    {
        return m_appleDrive.SetLockedOnAppleDrive (locked);
    }

    m_browser.GetSelection().GetSelectedEntries (entries);

    for (const FileEntry & entry : entries)
    {
        Append (outcome, m_browser.GetOperations().SetAttributes (image, BrowserRowPaths::GetEntryPath (m_browser.GetLocation(), entry), MakeLockAttributes (entry, locked), entry.catalogIndex));
    }

    if (outcome.written > 0)
    {
        FinishWrite (imagePath);
    }

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::ApplyProperties
//
//  The name first, as a locked file can't be renamed, then the attributes
//  under the new name.
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::Outcome CassoExplorerActions::ApplyProperties (std::vector<FileEntry> entries, const AppleFileProperties::Edits & edits)
{
    Outcome                 outcome;
    std::wstring            imagePath = m_browser.GetLocation().path;
    std::string             image     = TextEncoding::WideToNarrow (imagePath);



    if (m_browser.IsAppleDriveLocation())
    {
        return m_appleDrive.ApplyPropertiesOnAppleDrive (std::move (entries), edits);
    }


    if (edits.nameEdited && entries.size() == 1)
    {
        Append (outcome, m_browser.GetOperations().Rename (image, BrowserRowPaths::GetEntryPath (m_browser.GetLocation(), entries[0]), TextEncoding::WideToNarrow (edits.name),
                                                           entries[0].catalogIndex));

        entries[0].name = TextEncoding::WideToNarrow (edits.name);
    }

    for (const FileEntry & entry : entries)
    {
        if (edits.ChangesAttributes() && outcome.Succeeded())
        {
            Append (outcome, m_browser.GetOperations().SetAttributes (image, BrowserRowPaths::GetEntryPath (m_browser.GetLocation(), entry),
                                                                      AppleFileProperties::MakeAttributes (entry, m_browser.GetVolumeKind(), edits), entry.catalogIndex));
        }
    }

    if (outcome.written > 0)
    {
        FinishWrite (imagePath);
    }

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::ConvertSelected
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::Outcome CassoExplorerActions::ConvertSelected (std::string & outNewName)
{
    Outcome                   outcome;
    std::vector<FileEntry>    entries;
    std::vector<std::string>  made;
    std::wstring              report;
    VolumeKind                volume    = m_browser.GetVolumeKind();
    BasicConversion::Kind     kind      = BasicConversion::Kind::None;
    std::string               name;



    outNewName.clear();
    m_browser.GetSelection().GetSelectedEntries (entries);

    for (const FileEntry & entry : entries)
    {
        Outcome  one;

        kind = entry.isDirectory ? BasicConversion::Kind::None : BasicConversion::GetKind (volume, entry.type);

        if (kind == BasicConversion::Kind::None)
        {
            report += std::format (L"{}{} isn't a BASIC program or a text file.", report.empty() ? L"" : L"\n", TextEncoding::NarrowToWide (entry.name));
            continue;
        }

        one = ConvertOne (entry, kind, made, name);

        if (one.Succeeded())
        {
            made.push_back (name);
            outcome.written += one.written;
        }
        else
        {
            report += std::format (L"{}{}", report.empty() ? L"" : L"\n", one.message.empty() ? std::format (L"{} wasn't converted.", TextEncoding::NarrowToWide (entry.name)) : one.message);
            outcome.hr = one.hr;
        }
    }

    if (made.size() == 1)
    {
        outNewName = made.front();
    }

    if (!made.empty())
    {
        outcome.hr      = S_OK;
        outcome.warning = report.empty() ? std::wstring() : L"These files weren't converted:\n" + report;
    }
    else
    {
        outcome.hr      = FAILED (outcome.hr) ? outcome.hr : E_INVALIDARG;
        outcome.message = (entries.size() == 1) ? report : L"These files weren't converted:\n" + report;
    }

    if (outcome.written > 0)
    {
        FinishWrite (m_browser.GetLocation().path);
    }

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::ConvertOne
//
//  One file converted into a new file beside it, whose name is not one in
//  the directory nor one in `made`. The image's write is finished by the
//  caller.
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::Outcome CassoExplorerActions::ConvertOne (const FileEntry & entry, BasicConversion::Kind kind, const std::vector<std::string> & made, std::string & outNewName)
{
    Outcome                   outcome;
    std::string               image     = TextEncoding::WideToNarrow (m_browser.GetLocation().path);
    std::string               directory = m_browser.GetLocation().innerPath;
    VolumeKind                volume    = m_browser.GetVolumeKind();
    std::vector<std::string>  taken;
    FilePayload               source;
    FilePayload               converted;
    std::wstring              error;
    HRESULT                   hr        = S_OK;



    if (m_browser.IsAppleDriveLocation())
    {
        return m_appleDrive.ConvertOnAppleDrive (entry, kind, made, outNewName);
    }

    Append (outcome, m_browser.GetOperations().Read (image, BrowserRowPaths::GetEntryPath (m_browser.GetLocation(), entry), source, entry.catalogIndex));

    if (!outcome.Succeeded())
    {
        return outcome;
    }

    hr = BasicConversion::Convert (source, volume, kind, converted, error);

    if (FAILED (hr))
    {
        ActionsCopy::AppendMessage (outcome, hr, std::format (L"{} wasn't converted. {}", TextEncoding::NarrowToWide (entry.name), error));
        return outcome;
    }

    taken = GetEntryNames (image, directory);
    taken.insert (taken.end(), made.begin(), made.end());

    outNewName = BasicConversion::MakeName (entry.name, volume, kind, taken);

    Append (outcome, m_browser.GetOperations().WritePayload (image, directory.empty() ? outNewName : directory + "/" + outNewName, converted));

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::IsNameTaken
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerActions::IsNameTaken (const std::wstring & folder, const std::wstring & fileName) const
{
    return !folder.empty() && !fileName.empty() && m_fs.Exists (BrowserRowPaths::JoinPath (folder, fileName));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::CreateImage
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::Outcome CassoExplorerActions::CreateImage (const std::wstring & folder, const std::wstring & fileName, const DiskOperations::NewDiskRequest & request)
{
    Outcome       outcome;
    std::wstring  path = BrowserRowPaths::JoinPath (folder, fileName);
    HRESULT       hr   = S_OK;



    if (fileName.empty() || m_fs.Exists (path))
    {
        outcome.hr      = HRESULT_FROM_WIN32 (ERROR_FILE_EXISTS);
        outcome.message = fileName.empty() ? L"Enter a file name for the new disk." : fileName + L" already exists.";
        return outcome;
    }

    Append (outcome, m_browser.GetOperations().Create (TextEncoding::WideToNarrow (path), request));

    if (outcome.written > 0 && m_browser.GetLocation() == Location::MakeHostFolder (folder))
    {
        hr = m_browser.Reload (false);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::GetFormatTarget
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoExplorerActions::GetFormatTarget() const
{
    std::vector<std::wstring>  paths;



    if (m_browser.IsImageLocation())
    {
        return m_browser.GetLocation().path;
    }

    if (m_browser.GetSelection().AreSelectedRowsImages())
    {
        m_browser.GetSelection().GetSelectedHostPaths (paths);

        if (paths.size() == 1)
        {
            return paths[0];
        }
    }

    return std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::IsTargetPascal
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerActions::IsTargetPascal() const
{
    return IsImagePascal (GetFormatTarget());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::IsImagePascal
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerActions::IsImagePascal (const std::wstring & image, bool canRead) const
{
    return GetImageKind (image, canRead) == VolumeKind::Pascal;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::GetImageKind
//
//  From the catalog the list or the preview read, or from the file system
//  the facts worker read for the list. The image is read here only when
//  canRead is set: the command bar's state is computed on every paint, so
//  the verbs that depend on the file system are left off until the facts
//  worker has read the image.
//
////////////////////////////////////////////////////////////////////////////////

VolumeKind CassoExplorerActions::GetImageKind (const std::wstring & image, bool canRead) const
{
    static constexpr VolumeKind  kNamedKinds[] = { VolumeKind::Dos33, VolumeKind::ProDos, VolumeKind::Pascal, VolumeKind::Hfs, VolumeKind::Cpm };



    VolumeListing    listing;
    VolumeFacts      volume;
    VolumeKind       kind  = VolumeKind::Unknown;
    ImageFacts     * facts = nullptr;
    bool             known = false;



    if (image.empty())
    {
        return VolumeKind::Unknown;
    }

    facts = &GetImageFacts (image);

    if (!facts->checkedKind)
    {
        if (m_browser.GetBrowserModel().TryGetCachedCatalog (image, listing, kind))
        {
            known = true;
        }
        else if (m_browser.TryGetVolumeFacts (image, facts->stamp, volume))
        {
            for (VolumeKind named : kNamedKinds)
            {
                if (volume.fileSystem == TextEncoding::NarrowToWide (VolumeImage::GetSystemName (named, volume.summary)))
                {
                    kind = named;
                }
            }

            known = true;
        }
        else if (canRead)
        {
            kind  = m_browser.GetOperations().List (TextEncoding::WideToNarrow (image), listing, kind).Succeeded() ? kind : VolumeKind::Unknown;
            known = true;
        }

        facts->kind        = known ? kind : VolumeKind::Unknown;
        facts->checkedKind = known;
    }

    return facts->kind;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::TryGetVolumeLabelVerb
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerActions::TryGetVolumeLabelVerb (VolumeKind kind, Verb & outVerb)
{
    switch (kind)
    {
        case VolumeKind::Dos33:  outVerb = Verb::ChangeVolumeNumber; return true;
        case VolumeKind::ProDos: outVerb = Verb::ChangeVolumeName;   return true;
        case VolumeKind::Pascal: outVerb = Verb::ChangeVolumeName;   return true;
        default:                                                    return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::TryGetVolumeLabel
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerActions::TryGetVolumeLabel (std::wstring & outLabel) const
{
    VolumeListing  listing;
    VolumeKind     kind   = VolumeKind::Unknown;
    bool           listed = m_browser.GetOperations().List (TextEncoding::WideToNarrow (GetFormatTarget()), listing, kind).Succeeded();



    outLabel = (kind == VolumeKind::Dos33) ? std::to_wstring (listing.volumeNumber) : TextEncoding::NarrowToWide (listing.volumeName);

    return listed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::SetVolumeName
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::Outcome CassoExplorerActions::SetVolumeName (const std::wstring & name)
{
    Outcome  outcome;



    Append (outcome, m_browser.GetOperations().SetVolumeName (TextEncoding::WideToNarrow (GetFormatTarget()), TextEncoding::WideToNarrow (name)));

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::SetVolumeNumber
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::Outcome CassoExplorerActions::SetVolumeNumber (Byte number)
{
    Outcome  outcome;



    Append (outcome, m_browser.GetOperations().SetVolumeNumber (TextEncoding::WideToNarrow (GetFormatTarget()), number));

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::GetImageFacts
//
//  The image's facts, emptied when its size or time is no longer what they
//  were found at, or when it can't be read.
//
////////////////////////////////////////////////////////////////////////////////

CassoExplorerActions::ImageFacts & CassoExplorerActions::GetImageFacts (const std::wstring & image) const
{
    FileStamp     stamp;
    HRESULT       hr    = m_browser.GetOperations().GetFileIo().Stat (TextEncoding::WideToNarrow (image), stamp);
    bool          known = m_imageFacts.contains (image);
    ImageFacts  * facts = nullptr;



    //  A folder of images browsed for a long time doesn't grow the facts
    //  without end.
    if (!known && m_imageFacts.size() >= kMaxImageFacts)
    {
        m_imageFacts.clear();
    }

    facts = &m_imageFacts[image];

    if (FAILED (hr) || facts->stamp.sizeBytes != stamp.sizeBytes || facts->stamp.modifiedUnix != stamp.modifiedUnix)
    {
        *facts       = ImageFacts();
        facts->stamp = stamp;
    }

    return *facts;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::GetTargetBlockCount
//
//  The blocks the image a raw block read or write goes to has: 280 for a
//  floppy, and the volume's blocks for a larger image. An image that can't be
//  read is taken as a floppy, which the read or write then reports.
//
////////////////////////////////////////////////////////////////////////////////

int CassoExplorerActions::GetTargetBlockCount (const std::wstring & image) const
{
    HRESULT             hr     = S_OK;
    std::string         target = TextEncoding::WideToNarrow (image.empty() ? GetFormatTarget() : image);
    int                 blocks = ProDosSkeleton::kTotalBlocks;
    vector<Byte>        bytes;
    vector<Byte>        sectors;
    SectorDecodeReport  report;



    hr = m_browser.GetOperations().GetFileIo().ReadAllBytes (target, bytes);
    CHR (hr);

    hr = VolumeImage::Load (bytes, target, sectors, report);
    CHR (hr);

    blocks = ProDosSkeleton::GetBlockCount (sectors.size());

Error:
    return blocks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::KrunchImage
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::Outcome CassoExplorerActions::KrunchImage()
{
    Outcome  outcome;



    Append (outcome, m_browser.GetOperations().Krunch (TextEncoding::WideToNarrow (GetFormatTarget())));

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerActions::FormatImage
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::Outcome CassoExplorerActions::FormatImage (const DiskOperations::NewDiskRequest & request)
{
    Outcome       outcome;
    std::wstring  target = GetFormatTarget();



    if (target.empty())
    {
        outcome.hr      = E_INVALIDARG;
        outcome.message = L"Select one disk image to format.";
        return outcome;
    }

    Append (outcome, m_browser.GetOperations().Init (TextEncoding::WideToNarrow (target), request));

    if (outcome.written > 0)
    {
        FinishWrite (target);
    }

    return outcome;
}
