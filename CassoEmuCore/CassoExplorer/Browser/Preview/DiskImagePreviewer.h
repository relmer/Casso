#pragma once

#include "Pch.h"

#include "CassoExplorer/Browser/BrowserParts.h"
#include "CassoExplorer/Browser/Preview/IImagePreviews.h"
#include "CassoExplorer/Browser/Preview/PreviewParts.h"
#include "CassoExplorer/CassoExplorerShellListings.h"
#include "CassoExplorer/Model/DiskImageCatalog.h"
#include "CassoExplorer/Model/PreviewDecoder.h"
#include "Devices/Disk/Partitions/PartitionAccess.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePreviewer
//
//  The preview of a disk image and of a file in one: the image's catalog, its
//  partitions, its WOZ details, the saved game on a Wizardry or other game
//  disk, and a file read from the image.
//
////////////////////////////////////////////////////////////////////////////////

class DiskImagePreviewer : public IImagePreviews
{
public:
    using ImageDecodes  = CassoExplorerListings<Byte>;
    using ImageListings = CassoExplorerListings<ImageContents>;

    DiskImagePreviewer (const BrowserParts & parts, const PreviewParts & previewParts);

    //  The first decode of a WOZ or NIB image, made on a separate thread so a
    //  slow decode never blocks the window.
    ImageDecodes  & GetDecodes  () { return m_decodes; }

    //  The catalog of a large image, read on a separate thread for the same
    //  reason.
    ImageListings & GetListings () { return m_listings; }

    //  True when a catalog preview since the last call is waiting on a small
    //  image's listing. The previous preview is restored until it arrives.
    bool  TakeListingPending () { return std::exchange (m_isListingPending, false); }

    void  PreviewImageCatalog (const std::wstring & imagePath) override;
    void  PreviewEntry        (const std::wstring                      & imagePath,
                               const std::string                       & entryPath,
                               const FileEntry                         & entry,
                               VolumeKind                                kind,
                               std::span<const Byte>                     diskSectors = {},
                               std::span<const std::vector<Byte>>        otherDisks  = {}) override;

private:
    using DetailIterator = std::vector<std::pair<std::wstring, std::wstring>>::iterator;

    static constexpr const wchar_t *  kAnalysisHeading = L"Casso analysis";

    bool                      IsDecodeReady     (const std::wstring & imagePath);
    static HRESULT            Decode            (const std::wstring & imagePath, std::vector<Byte> & outUnused);
    static HRESULT            ListImage         (IImageRecords * records, const std::wstring & imagePath, std::vector<ImageContents> & outContents);
    bool                      TryTakeListing    (const std::wstring & imagePath, ImageContents & outContents, bool & outIsWaiting, bool & outIsLarge);
    bool                      TryDecodeDiskSave (const std::wstring & imagePath, DecodedFile & outFile);
    bool                      PreviewSavedGame  (const std::wstring & imagePath, const VolumeListing & listing, VolumeKind kind);
    static const FileEntry  * FindSavedGame     (const VolumeListing & listing, VolumeKind kind);
    bool                      PreviewPartitions (const std::wstring & imagePath, PartitionLayoutKind layout, const std::vector<PartitionEntry> & entries, const std::wstring & error);
    void                      AddWozDetails     (const std::wstring & imagePath);

    BrowserParts                      m_parts;
    PreviewParts                      m_previewParts;
    ImageDecodes                      m_decodes;
    ImageListings                     m_listings;
    bool                              m_isListingPending = false;
    std::unordered_set<std::wstring>  m_decoded;
};
