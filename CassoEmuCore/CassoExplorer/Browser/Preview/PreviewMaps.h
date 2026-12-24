#pragma once

#include "Pch.h"

#include "CassoExplorer/CassoExplorerShellListings.h"
#include "FileTypes/DecodedFile.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "Machines/Apple2/Common/VolumeTypes.h"

struct PreviewContent;





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewMaps
//
//  The maze maps of a Wizardry saved game, drawn on a separate thread after
//  its text is previewed. Start takes a preview whose maps are sizes with no
//  pictures and starts drawing them. When a map arrives, the window calls
//  TakeArrived to add it to the preview.
//
//  Each drawing has a key made of the image's path, the file and a hash of
//  its bytes. A new key discards the drawing before it, and EndPreview
//  discards the drawing when the preview since BeginPreview didn't start or
//  continue one, so a map is added only to the preview it was drawn for.
//
////////////////////////////////////////////////////////////////////////////////

class PreviewMaps
{
public:
    //  A document's paragraphs in order, each shared with the thread that
    //  made it. Neither thread changes one after it is published.
    using Listings   = CassoExplorerListings<std::shared_ptr<const Paragraph>>;
    using Items      = Listings::Items;

    //  The maze sides beside a saved game's image, called on the drawing
    //  thread.
    using SideReader = std::function<void (const std::wstring & imagePath, std::vector<std::vector<Byte>> & outSides)>;

    //  What TakeArrived changed: nothing, only pictures whose space was laid
    //  out already, or the text or the number of paragraphs.
    enum class Change { None, Pictures, Document };

    //  The file whose maps are drawn. The disk's sectors are for item names.
    //  `areSidesPending` is set when the text was made without the sides.
    struct Source
    {
        std::wstring       imagePath;
        FileEntry          entry;
        VolumeKind         kind            = VolumeKind::Unknown;
        FilePayload        payload;
        std::vector<Byte>  diskSectors;
        bool               hasSides        = false;
        bool               areSidesPending = false;
    };

    void    SetTarget     (HWND hwnd, UINT message) { m_listings.SetTarget (hwnd, message); }
    bool    HasTarget     () const                  { return m_listings.HasTarget(); }
    void    SetSideReader (SideReader readSides)    { m_readSides = std::move (readSides); }

    void    BeginPreview  () { m_isInUse = false; }
    void    EndPreview    ();
    void    Start         (const Source & source, PreviewContent & ioPreview);
    Change  TakeArrived   (PreviewContent & ioPreview);

    //  Whether the preview has maps that haven't arrived.
    bool    IsPending     () const { return !m_key.empty() && !m_isDone; }

private:
    //  How a drawing publishes its maps and checks whether it was discarded.
    //  Both are set and called on the drawing thread.
    struct Run
    {
        Listings::Progress  publish;
        Listings::Stopped   isStopped;
    };

    void                 Cancel     ();
    Change               Merge      (PreviewContent & ioPreview) const;
    static std::wstring  GetKey     (const Source & source);
    static bool          IsReserved (const Paragraph & paragraph);
    static bool          IsSameText (const Paragraph & shown, const Paragraph & drawn);
    static void          ReadSides  (const std::wstring & imagePath, std::vector<std::vector<Byte>> & outSides);
    static HRESULT       Draw       (const Source & source, const SideReader & readSides, const Run & run, Items & outItems);
    static void          AddDrawn   (const std::vector<Paragraph> & paragraphs, Items & ioItems);

    Listings      m_listings;
    SideReader    m_readSides = ReadSides;
    std::wstring  m_key;
    Items         m_items;
    bool          m_isDone    = false;
    bool          m_isInUse   = false;
};
