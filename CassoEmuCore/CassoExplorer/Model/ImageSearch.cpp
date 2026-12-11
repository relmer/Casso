#include "Pch.h"

#include "CassoExplorer/Model/ImageSearch.h"
#include "CassoExplorer/Model/CatalogModel.h"
#include "CassoExplorer/Model/DiskOperations.h"
#include "CassoExplorer/Model/ImageFileSearchSources.h"
#include "CassoExplorer/Model/SearchExpression.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Common/AppleFileName.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ImageSearch::Search
//
////////////////////////////////////////////////////////////////////////////////

void ImageSearch::Search (
    IDiskFileIo                                    & fileIo,
    const std::wstring                             & image,
    const SearchExpression                         & expression,
    size_t                                           maxItems,
    const std::function<bool()>                    & isStopped,
    std::vector<IShellItemVerbs::ShellFolderItem>  & outItems)
{
    DiskOperations            operations (fileIo);
    std::vector<std::string>  pending = { std::string() };
    size_t                    read    = 0;
    std::string               path    = TextEncoding::WideToNarrow (image);
    bool                      stopped = isStopped && isStopped();



    operations.KeepImageOpen();

    while (!stopped && !pending.empty() && read < kMaxDirectories && outItems.size() < maxItems)
    {
        std::string             directory = pending.back();
        VolumeListing           listing;
        VolumeKind              kind      = VolumeKind::Dos33;
        DiskOperations::Result  result    = operations.List (path, directory, listing, kind);
        std::wstring            shownIn   = image;

        pending.pop_back();
        read++;

        if (!result.Succeeded())
        {
            continue;
        }

        if (!directory.empty())
        {
            shownIn += L"\\" + AppleFileName::ToDisplay (directory);
            std::replace (shownIn.begin(), shownIn.end(), L'/', L'\\');
        }

        for (const FileEntry & file : listing.entries)
        {
            IShellItemVerbs::ShellFolderItem  entry;
            SearchExpression::FileFacts       facts;
            __time64_t                        when    = (__time64_t) file.modifiedUnix;
            tm                                parts   = {};
            std::string                       inImage = directory.empty() ? file.name : directory + "/" + file.name;
            ImageFileSearchSources            sources (operations, path, inImage, file, kind);

            stopped = isStopped && isStopped();

            if (stopped || outItems.size() >= maxItems)
            {
                break;
            }

            if (file.isDirectory)
            {
                pending.push_back (inImage);
            }

            entry.name      = AppleFileName::ToDisplay (file.name);
            entry.sizeBytes = file.hasEofBytes ? file.eofBytes : (uint64_t) file.sizeUnits * CatalogModel::GetUnitBytes (file, kind);

            //  A file system's dates are wall-clock times, stored as if UTC.
            facts.name      = entry.name;
            facts.path      = shownIn + L"\\" + entry.name;
            facts.isFolder  = file.isDirectory;
            facts.sizeBytes = entry.sizeBytes;
            facts.modified  = { file.hasModified && _gmtime64_s (&parts, &when) == 0, parts.tm_year + 1900, parts.tm_mon + 1, parts.tm_mday };

            if (!expression.Matches (facts, sources))
            {
                continue;
            }

            entry.id             = facts.path;
            entry.typeText       = CatalogModel::GetEntryTypeText (file, kind);
            entry.modifiedUnix   = file.modifiedUnix;
            entry.hasModified    = file.hasModified;
            entry.modifiedLocal  = true;
            entry.isFolder       = file.isDirectory;
            entry.folder         = shownIn;
            entry.imagePath      = image;
            entry.catalogIndex   = file.catalogIndex;
            entry.imageDirectory = directory;
            outItems.push_back (std::move (entry));
        }
    }
}
