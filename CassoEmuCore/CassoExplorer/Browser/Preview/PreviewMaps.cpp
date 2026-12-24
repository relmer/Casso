#include "Pch.h"

#include "CassoExplorer/Browser/Preview/PreviewMaps.h"
#include "CassoExplorer/Model/PreviewDecoder.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/Archives/ContainerDiskFileIo.h"
#include "FileTypes/FileFormatTable.h"
#include "FileTypes/WizardryMaze.h"
#include "Seams/Win32DiskFileIo.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewMaps::Start
//
//  Starts drawing the maps of a preview just made. When the same file is
//  previewed again, its drawing continues and the maps drawn so far are added
//  at once. A finished drawing is made again when the maze sides changed since.
//
////////////////////////////////////////////////////////////////////////////////

void PreviewMaps::Start (const Source & source, PreviewContent & ioPreview)
{
    std::wstring  key       = GetKey (source);
    bool          hasMaps   = source.areSidesPending || std::any_of (ioPreview.paragraphs.begin(), ioPreview.paragraphs.end(), IsReserved);
    bool          isChanged = m_isDone && (source.areSidesPending || m_items.size() != ioPreview.paragraphs.size());
    bool          isTaken   = false;
    Items         unused;
    HRESULT       hr        = S_OK;



    if (!HasTarget() || !hasMaps)
    {
        return;
    }

    if (key != m_key || isChanged)
    {
        std::shared_ptr<Run>  run = std::make_shared<Run>();

        Cancel();
        m_key = key;

        m_listings.SetProgressSetter ([run] (Listings::Progress publish)  { run->publish   = std::move (publish);   });
        m_listings.SetStoppedSetter  ([run] (Listings::Stopped isStopped) { run->isStopped = std::move (isStopped); });
        m_listings.SetLister         ([run, source, readSides = m_readSides] (const std::wstring &, Items & outItems)
        {
            return Draw (source, readSides, *run, outItems);
        });

        isTaken = m_listings.TryTake (m_key, m_key, unused, hr);
        IGNORE_RETURN_VALUE (isTaken, false);
    }

    m_isInUse = true;
    Merge (ioPreview);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewMaps::EndPreview
//
////////////////////////////////////////////////////////////////////////////////

void PreviewMaps::EndPreview()
{
    if (!m_isInUse)
    {
        Cancel();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewMaps::Cancel
//
////////////////////////////////////////////////////////////////////////////////

void PreviewMaps::Cancel()
{
    if (!m_key.empty())
    {
        m_listings.Discard (m_key);
    }

    m_key.clear();
    m_items.clear();
    m_isDone = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewMaps::TakeArrived
//
//  Adds the maps that arrived since the last call to the preview.
//
////////////////////////////////////////////////////////////////////////////////

PreviewMaps::Change PreviewMaps::TakeArrived (PreviewContent & ioPreview)
{
    std::vector<std::wstring>  keys      = m_listings.TakeArrivedKeys();
    bool                       isCurrent = IsPending() && std::find (keys.begin(), keys.end(), m_key) != keys.end();
    Items                      items;
    HRESULT                    hr        = S_OK;



    if (!isCurrent)
    {
        return Change::None;
    }

    m_isDone = m_listings.TryTake (m_key, m_key, items, hr);

    if (!m_isDone && !m_listings.TryGetLatest (m_key, items))
    {
        return Change::None;
    }

    if (FAILED (hr) || items.empty())
    {
        return Change::None;
    }

    m_items = std::move (items);

    return Merge (ioPreview);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewMaps::Merge
//
//  A document's maps don't change once drawn, so only paragraphs with no
//  picture are replaced.
//
////////////////////////////////////////////////////////////////////////////////

PreviewMaps::Change PreviewMaps::Merge (PreviewContent & ioPreview) const
{
    Change  change = Change::None;



    if (m_items.empty() || ioPreview.kind != PreviewContent::Kind::Document)
    {
        return change;
    }

    if (m_items.size() != ioPreview.paragraphs.size())
    {
        ioPreview.paragraphs.clear();
        ioPreview.paragraphs.resize (m_items.size());
        change = Change::Document;
    }

    for (size_t i = 0; i < m_items.size(); i++)
    {
        Paragraph        & shown  = ioPreview.paragraphs[i];
        const Paragraph  & drawn  = *m_items[i];
        bool               isSame = IsSameText (shown, drawn);

        if (!shown.picture.empty() || (isSame && drawn.picture.empty()))
        {
            continue;
        }

        change = (std::max) (change, isSame ? Change::Pictures : Change::Document);
        shown  = drawn;
    }

    return change;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewMaps::GetKey
//
//  The hash changes when the characters are edited, since the party's square
//  is in their records.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring PreviewMaps::GetKey (const Source & source)
{
    std::string_view  bytes ((const char *) source.payload.bytes.data(), source.payload.bytes.size());



    return std::format (L"{}|{}|{}|{:x}", source.imagePath, TextEncoding::NarrowToWide (source.entry.name), source.entry.catalogIndex, std::hash<std::string_view>() (bytes));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewMaps::IsReserved
//
//  A map's size with no picture.
//
////////////////////////////////////////////////////////////////////////////////

bool PreviewMaps::IsReserved (const Paragraph & paragraph)
{
    return paragraph.picture.empty() && paragraph.width > 0 && paragraph.height > 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewMaps::IsSameText
//
//  Whether two paragraphs differ at most in the picture, so the text is laid
//  out the same with either. The roster's table is the same in both texts.
//
////////////////////////////////////////////////////////////////////////////////

bool PreviewMaps::IsSameText (const Paragraph & shown, const Paragraph & drawn)
{
    return shown.runs == drawn.runs && shown.width == drawn.width && shown.height == drawn.height && (shown.table == nullptr) == (drawn.table == nullptr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewMaps::ReadSides
//
//  With a file reader separate from the window's, since it is called on the
//  drawing thread.
//
////////////////////////////////////////////////////////////////////////////////

void PreviewMaps::ReadSides (const std::wstring & imagePath, std::vector<std::vector<Byte>> & outSides)
{
    Win32DiskFileIo      disk;
    ContainerDiskFileIo  io { disk };



    WizardryMaze::FindSides (io, TextEncoding::WideToNarrow (imagePath), outSides);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewMaps::Draw
//
//  On the drawing thread, the whole file decoded with its maps. The document
//  is published once its maps' sizes are known, and again after each level.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PreviewMaps::Draw (const Source & source, const SideReader & readSides, const Run & run, Items & outItems)
{
    HRESULT                         hr      = S_OK;
    FileFacts                       facts   = FileFacts::From (source.entry, source.kind);
    FileFormat                      format  = FileFormatTable::Identify (source.entry, source.kind, source.payload.bytes);
    std::vector<std::vector<Byte>>  sides;
    DecodeOptions                   options;
    DecodedFile                     file;
    std::wstring                    error;



    outItems.clear();

    if (source.hasSides && readSides)
    {
        readSides (source.imagePath, sides);
    }

    facts.resourceFork  = source.payload.resourceFork;
    options.diskSectors = source.diskSectors;
    options.otherDisks  = sides;
    options.onMapsDrawn = [&run, &outItems] (const std::vector<Paragraph> & paragraphs)
    {
        AddDrawn (paragraphs, outItems);

        if (run.publish)
        {
            run.publish (outItems);
        }

        return !run.isStopped || !run.isStopped();
    };

    hr = FileFormatTable::Decode (format, source.payload.bytes, facts, options, file, error);
    CHR (hr);

    AddDrawn (file.paragraphs, outItems);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewMaps::AddDrawn
//
//  Copies each paragraph that is new or whose picture is new. The others are
//  shared with the documents published before.
//
////////////////////////////////////////////////////////////////////////////////

void PreviewMaps::AddDrawn (const std::vector<Paragraph> & paragraphs, Items & ioItems)
{
    ioItems.resize (paragraphs.size());

    for (size_t i = 0; i < paragraphs.size(); i++)
    {
        if (ioItems[i] == nullptr || (ioItems[i]->picture.empty() && !paragraphs[i].picture.empty()))
        {
            ioItems[i] = std::make_shared<const Paragraph> (paragraphs[i]);
        }
    }
}





