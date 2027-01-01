#include "Pch.h"

#include "Ui/Debugger/Panes/SourcePane.h"
#include "Ui/Debugger/PascalSourcePlaces.h"
#include "Ui/Debugger/SourceBannerText.h"
#include "Ui/Debugger/SourceLineLookup.h"
#include "Ui/Debugger/SourceLineText.h"
#include "Ui/Debugger/SourceMacroPlaces.h"
#include "Ui/Debugger/SourceRows.h"
#include "Ui/Debugger/SourceLineText.h"
#include "Ui/Debugger/BreakpointActions.h"
#include "Ui/Debugger/CodeMargins.h"
#include "Ui/Debugger/DisassemblyCells.h"
#include "Ui/Debugger/GutterGlyph.h"
#include "Ui/Debugger/HeatStrip.h"
#include "Core/TextEncoding.h"
#include "Core/UnicodeSymbols.h"
#include "Ui/AppleKeyText.h"
#include "Debugger/Source/SourcePathList.h"
#include "Debugger/SymbolDescriptions.h"
#include "CLexer.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::SourcePane
//
////////////////////////////////////////////////////////////////////////////////

SourcePane::SourcePane (DxuiTextView * view, DxuiInfoBar * banner, FindFn find, RunFn run) :
    m_view   (view),
    m_banner (banner),
    m_find   (std::move (find)),
    m_run    (std::move (run))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::Configure
//
//  The glyph margin and the heat strip after it are the disassembly's
//  (CodeMargins): the same widths, from the view's left edge.
//
////////////////////////////////////////////////////////////////////////////////

void SourcePane::Configure (HWND hwnd)
{
    m_view->SetOwnerWindow        (hwnd);
    m_view->SetNoWrap             (true);
    m_view->SetColumnCap          (SourceRows::kTextCell, SourceRows::kAnnotationColumn);
    m_view->SetColumnGap          (SourceRows::kNumberCell, SourceRows::kArrowGapCells);
    m_view->SetFirstClippedColumn (SourceRows::kAnnotationCell);
    m_view->SetFixedCells         (SourceRows::kTextCell);
    m_view->SetGutter             (CodeMargins::kGlyphDip, CodeMargins::kIconDip);
    m_view->SetGlyphCenterDip     (CodeMargins::kGlyphCenterDip);
    m_view->SetGutterBand         (CodeMargins::kGlyphDip, CodeMargins::kHeatDip);
    m_view->SetRowFocus           (true);
    m_view->SetCaretCell          (SourceRows::kTextCell);
    m_banner->SetSeverity         (DxuiInfoBar::Severity::Info);
    m_banner->SetOnAction         ([this] (size_t)
    {
        if (m_isBrowseShown)
        {
            if (m_onBrowse)
            {
                m_onBrowse();
            }
        }
        else if (!m_isLoose)
        {
            ToggleBody();
        }
        else if (m_onLoadSymbols)
        {
            m_onLoadSymbols();
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::SetStyle
//
////////////////////////////////////////////////////////////////////////////////

void SourcePane::SetStyle (const SourceRowStyle & style)
{
    if (style == m_style)
    {
        return;
    }

    m_style        = style;
    m_isStyleStale = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::SetHeat
//
//  While heat is on, the gutter is wider by the heat strip.
//
////////////////////////////////////////////////////////////////////////////////

void SourcePane::SetHeat (const std::optional<HeatMapView::Palette> & palette)
{
    if (palette.has_value() != m_heatPalette.has_value())
    {
        m_isStyleStale = true;
    }

    m_heatPalette = palette;
    m_view->SetGutter (CodeMargins::kGlyphDip + (palette.has_value() ? CodeMargins::kHeatDip : 0), CodeMargins::kIconDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::SetLineNumbersShown
//
////////////////////////////////////////////////////////////////////////////////

void SourcePane::SetLineNumbersShown (bool shown)
{
    m_isStyleStale       = m_isStyleStale || shown != m_isLineNumbersShown;
    m_isLineNumbersShown = shown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::SetAssembler
//
//  The user's choice of whose grammar colors this document, or Any to go by
//  what the file's text shows.
//
////////////////////////////////////////////////////////////////////////////////

void SourcePane::SetAssembler (SourceSyntax::Assembler assembler)
{
    if (assembler == m_assemblerChoice)
    {
        return;
    }

    m_assemblerChoice = assembler;
    m_isStyleStale    = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::GetAssembler
//
//  The grammar this document is colored with: the user's choice, or the one
//  its text shows.
//
////////////////////////////////////////////////////////////////////////////////

SourceSyntax::Assembler SourcePane::GetAssembler() const
{
    return (m_assemblerChoice != SourceSyntax::Assembler::Any) ? m_assemblerChoice : m_detected;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::Apply
//
//  A debug file loaded again starts the document over. Its file is found when
//  the window first gives it one; a dropped file stays until it gives another.
//
////////////////////////////////////////////////////////////////////////////////

void SourcePane::Apply (const DebuggerViewSnapshot & snapshot)
{
    std::wstring  loadedFor;
    bool          keepDrop  = false;



    m_heatLevels = snapshot.heatColumns;

    m_bookmarkAddresses.clear();
    m_pascalBookmarks.clear();

    for (const DebuggerViewSnapshot::WatchLine & bookmark : snapshot.bookmarks)
    {
        if (bookmark.processor == DebugProcessor::Z80)
        {
            continue;
        }

        m_bookmarkAddresses.insert (bookmark.address);

        for (const PascalSourcePlaces::Line & line : PascalSourcePlaces::FindLinesAt (snapshot, DebugAddress::MakeInSpace (bookmark.space, bookmark.address)))
        {
            m_pascalBookmarks.insert ({ line.file, line.line });
        }
    }

    //  A loose file keeps its text whatever debug file comes and goes.
    if (m_isLoose)
    {
        m_state = snapshot.source.has_value() ? *snapshot.source : DebuggerViewSnapshot::SourceState();
        Rebuild();
        return;
    }

    if (!snapshot.source.has_value())
    {
        if (m_state.has_value())
        {
            m_state.reset();
            m_lines.clear();
            m_fileId   = -1;
            m_rowsLine = -1;
            m_view->SetRows ({});
            m_rowLines.clear();
            m_banner->SetText (L"");
        }

        return;
    }

    loadedFor = snapshot.source->debugFilePath + SourcePathList::Utf8ToWide (snapshot.source->contentKey);

    if (loadedFor != m_loadedFor)
    {
        m_loadedFor  = loadedFor;
        m_fileId     = -1;
        m_isDropped  = false;
        m_macroLevel = 0;
        m_rowsFileId = -2;
    }

    m_state  = snapshot.source;
    keepDrop = m_isDropped && m_docFileId == m_droppedAt;

    m_disabledIds.clear();

    for (const DebuggerViewSnapshot::BreakpointLine & bp : snapshot.breakpoints)
    {
        if (!bp.enabled)
        {
            m_disabledIds.insert (bp.id);
        }
    }

    if (m_docFileId >= 0 && m_docFileId != m_fileId && !keepDrop)
    {
        LoadFile (m_docFileId);
    }
    else if (m_state->pascalText != m_pascalText && !m_isLoose && !m_isDropped && m_state->IsPascalFile (m_fileId) && m_state->FindText (m_fileId) != nullptr)
    {
        //  The user's labels change decompiled Pascal, and not its lines' numbers.
        LoadFile (m_fileId);
        m_areLinesNew = true;
    }

    m_pascalText = m_state->pascalText;

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::SetFile
//
////////////////////////////////////////////////////////////////////////////////

void SourcePane::SetFile (int fileId)
{
    if (fileId == m_docFileId)
    {
        return;
    }

    m_docFileId       = fileId;
    m_isDropped       = false;
    m_isLoose         = false;
    m_pendingTopLine  = 0;
    m_pendingCentered = false;
    m_assemblerChoice = SourceSyntax::Assembler::Any;

    if (fileId < 0)
    {
        m_lines.clear();
        m_fileId     = -1;
        m_rowsFileId = -2;
        m_view->SetRows ({});
        m_rowLines.clear();
        m_banner->SetText (L"");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::GetTopSourceLine
//
//  The source line whose row holds the view's top line: a long line wraps to
//  several view lines, so the two are not the same count. A view not laid
//  out -- a document behind another tab -- cannot say, and gives 0; so does a
//  line still waiting to be placed, which is given back as it is.
//
////////////////////////////////////////////////////////////////////////////////

int SourcePane::GetTopSourceLine() const
{
    int  top  = m_view->GetTopLine();
    int  line = 0;



    if (m_pendingTopLine > 0)
    {
        return m_pendingTopLine;
    }

    for (int row = 0; row < (int) m_rowLines.size(); row++)
    {
        int  first = m_view->GetFirstLineOfRow (row);

        if (first < 0 || first > top)
        {
            break;
        }

        line = (m_rowLines[(size_t) row] > 0) ? m_rowLines[(size_t) row] : line;
    }

    return line;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::SetTopSourceLine
//
//  Placed once the rows are laid out; until then it waits, as ScrollTo does.
//  The line is the view's active row, as a click on it makes it. A centered
//  line goes as near the middle of the view as the scroll allows.
//
////////////////////////////////////////////////////////////////////////////////

void SourcePane::SetTopSourceLine (int line, bool isCentered)
{
    int  first = (line > 0) ? m_view->GetFirstLineOfRow (GetRowOfLine (line)) : -1;
    int  cap   = std::max (1, m_view->GetLineCap());



    m_pendingTopLine  = (first < 0) ? line : 0;
    m_pendingCentered = (first < 0) && isCentered;

    if (first >= 0)
    {
        m_view->SetTopLine  (isCentered ? std::max (0, first - (cap - 1) / 2) : first);
        m_view->SetFocusRow (GetRowOfLine (line));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::LoadFile
//
////////////////////////////////////////////////////////////////////////////////

void SourcePane::LoadFile (int fileId)
{
    SourceLookup  lookup;
    std::string   name;



    for (const DebugSourceFile & record : m_state->files)
    {
        if (record.id == fileId)
        {
            name = record.name;

            if (m_state->FindText (fileId) != nullptr)
            {
                lookup.match = SourceMatch::Exact;
                lookup.text  = *m_state->FindText (fileId);
            }
            else
            {
                lookup = m_find (record, m_state->debugFilePath, m_state->programKey);
            }
        }
    }

    m_fileId    = fileId;
    m_match     = lookup.match;
    m_isDropped = false;
    m_foundPath = lookup.path;
    m_lines     = SourceRows::SplitLines (lookup.text);
    m_detected  = SourceSyntax::DetectAssembler (m_lines);
    m_listing   = SourceSyntax::DetectListing (m_lines);
    m_isC       = CLexer::IsCFile (lookup.path.empty() ? SourcePathList::Utf8ToWide (name) : lookup.path);
    m_isPascal  = m_state->IsPascalFile (fileId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::Rebuild
//
//  The rows when anything they show has changed, and the banner.
//
////////////////////////////////////////////////////////////////////////////////

void SourcePane::Rebuild()
{
    int                                   marked       = (!m_isLoose && GetShownFileId() == m_fileId) ? GetShownLine() : -1;
    std::set<int>                         breakpoints;
    std::set<int>                         disabled;
    std::set<int>                         bookmarks;
    bool                                  isRowsStale  = false;
    int                                   top          = m_view->GetTopLine();
    int                                   depth        = 0;
    int                                   level        = SourceMacroPlaces::GetMacroLevel (*m_state, m_macroLevel);
    bool                                  holdsPc      = false;
    bool                                  isBrowse     = false;
    std::pair<int, int>                   shown        = SourceMacroPlaces::GetPlace (*m_state, (level > 0) ? level : -1);
    std::pair<int, int>                   invokedBy    = (level > 0) ? SourceMacroPlaces::GetPlace (*m_state, level - 1) : std::pair<int, int> { -1, 0 };
    std::string                           invokedName;
    std::wstring                          bannerText;
    std::wstring                          elsewhere;
    std::vector<DxuiTextView::Row>        rows;
    std::vector<int>                      rowLines;
    auto                                  heat         = (m_heatPalette.has_value() && !m_isLoose && m_state->lineRanges != nullptr) ? m_heatLevels : nullptr;
    std::set<std::pair<int, int>>         unmatched    = (m_state->unmatchedLines != nullptr) ? *m_state->unmatchedLines : std::set<std::pair<int, int>>();



    for (const std::tuple<int, int, int> & bp : m_state->breakpointLines)
    {
        if (std::get<0> (bp) == m_fileId)
        {
            breakpoints.insert (std::get<1> (bp));

            if (m_disabledIds.contains (std::get<2> (bp)))
            {
                disabled.insert (std::get<1> (bp));
            }
        }
    }

    //  A line with an enabled breakpoint and a disabled one shows enabled.
    for (const std::tuple<int, int, int> & bp : m_state->breakpointLines)
    {
        if (std::get<0> (bp) == m_fileId && !m_disabledIds.contains (std::get<2> (bp)))
        {
            disabled.erase (std::get<1> (bp));
        }
    }

    //  A bookmark is on the line whose code starts at its address.
    if (!m_bookmarkAddresses.empty() && !m_isLoose && m_bookmarkMark != nullptr && m_state->lineAddresses != nullptr)
    {
        for (auto each = m_state->lineAddresses->lower_bound ({ m_fileId, 0 }); each != m_state->lineAddresses->end() && each->first.first == m_fileId; ++each)
        {
            if (m_bookmarkAddresses.contains (each->second))
            {
                bookmarks.insert (each->first.second);
            }
        }
    }

    for (const auto & [file, line] : m_pascalBookmarks)
    {
        if (file == m_fileId && !m_isLoose && m_bookmarkMark != nullptr)
        {
            bookmarks.insert (line);
        }
    }

    isRowsStale = m_areLinesNew || m_rowsFileId != m_fileId || m_rowsLine != marked || m_rowsBreakpoints != breakpoints || m_rowsBookmarks != bookmarks ||
                  m_rowsDisabled != disabled || m_isStyleStale || m_rowsLineOperands != m_state->lineOperands || m_rowsHeatLevels != heat ||
                  m_rowsHover != m_hoverLine || (heat != nullptr && m_rowsUnmatched != unmatched);

    if (isRowsStale)
    {
        bool  isNewLine = m_rowsLine != marked || m_rowsFileId != m_fileId;

        std::map<int, std::pair<std::wstring, std::wstring>>  lineOperands;

        if (m_state->lineOperands != nullptr)
        {
            for (const auto & [place, operand] : *m_state->lineOperands)
            {
                if (place.first == m_fileId)
                {
                    lineOperands[place.second] = { AppleKeyText::ToSymbols (SourcePathList::Utf8ToWide (operand.first)), SourcePathList::Utf8ToWide (operand.second) };
                }
            }
        }

        rows = SourceRows::BuildRows (m_lines, marked, breakpoints, disabled, m_style, lineOperands, GetAssembler(), m_listing, m_isC ? SourceLanguage::C : m_isPascal ? SourceLanguage::Pascal : SourceLanguage::None, m_hoverLine);

        //  The bookmark's outline over the dot's place in each such line's
        //  glyph margin; a row is a line, in order.
        for (int line : bookmarks)
        {
            if (line >= 1 && line <= (int) rows.size())
            {
                DxuiTextView::Row  & row = rows[(size_t) line - 1];

                row.icon = (row.icon != nullptr) ? std::shared_ptr<const DxuiIconImage> (GutterGlyph::MakeOver (*row.icon, *m_bookmarkMark)) : m_bookmarkMark;
            }
        }

        rowLines = SourceRows::GetRowLines (rows);

        for (DxuiTextView::Row & row : rows)
        {
            if (!m_isLineNumbersShown && row.cells.size() > (size_t) SourceRows::kNumberCell)
            {
                row.cells[(size_t) SourceRows::kNumberCell].clear();
            }
        }

        if (heat != nullptr)
        {
            SourceRows::AddHeatStrips (rows, m_fileId, *m_state->lineRanges, *heat, *m_heatPalette, m_state->unmatchedLines.get(), m_state->lineMoreRanges.get());
        }

        //  For the same file the selection is left in place, so a drag across
        //  it and a copy survive a snapshot that changes only marks or colors.
        if (m_rowsFileId == m_fileId)
        {
            m_view->UpdateRows (std::move (rows));
        }
        else
        {
            m_view->SetRows (std::move (rows));
        }

        m_rowsHeatLevels   = heat;
        m_rowsUnmatched    = std::move (unmatched);
        m_rowLines         = std::move (rowLines);
        m_rowsDisabled     = disabled;
        m_rowsLineOperands = m_state->lineOperands;
        m_rowsHover        = m_hoverLine;
        m_isStyleStale = false;
        m_view->SetTopLine (top);

        if (isNewLine && marked > 0)
        {
            ScrollTo (marked);
        }

        m_areLinesNew     = false;
        m_rowsFileId      = m_fileId;
        m_rowsLine        = marked;
        m_rowsBreakpoints = std::move (breakpoints);
        m_rowsBookmarks   = std::move (bookmarks);
    }

    if (m_isLoose)
    {
        ShowLooseBanner();
        return;
    }

    //  Only the document the PC is in speaks of the macro: the invocation's,
    //  or the shown level's while a body is shown.
    holdsPc = m_fileId >= 0 && (m_fileId == m_state->fileId || (level > 0 && m_fileId == shown.first));
    depth   = (holdsPc && SourceMacroPlaces::CanShowBody (!m_lines.empty(), m_state->depth, m_state->bodyFileId, m_fileId)) ? m_state->depth : 0;

    //  A level's invocation in the same file goes by its line alone.
    if (invokedBy.first >= 0 && invokedBy.first != shown.first)
    {
        invokedName = GetFileName (invokedBy.first);
    }

    bannerText = SourceBannerText::GetBannerText (m_match, GetFileName (m_fileId), !m_lines.empty(), depth, level > 0,
                                                  GetFileName (shown.first), shown.second, invokedName, invokedBy.second,
                                                  m_isC ? m_state->debugFilePath : std::wstring());
    elsewhere  = m_isDropped ? std::wstring() : SourceBannerText::GetFoundElsewhereText (GetFileName (m_fileId), m_state->debugFilePath, m_foundPath, m_match == SourceMatch::Exact);

    if (!elsewhere.empty())
    {
        bannerText = bannerText.empty() ? elsewhere : elsewhere + L"\n" + bannerText;
    }

    if (m_state->isStale)
    {
        bannerText = bannerText.empty() ? SourceBannerText::GetStaleText (m_state->debugFilePath) : SourceBannerText::GetStaleText (m_state->debugFilePath) + L"\n" + bannerText;
    }

    m_banner->SetText (bannerText);

    //  The banner action: Browse... for a file not found, or for a copy from
    //  another folder whose hash isn't the debug file's, so another copy can
    //  be picked; or the macro's body.
    isBrowse = depth == 0 && m_fileId >= 0 && m_onBrowse &&
               ((m_match == SourceMatch::NotFound && m_lines.empty()) || (!elsewhere.empty() && m_match != SourceMatch::Exact));

    if ((depth > 0 || isBrowse) && m_banner->GetAction (0) == nullptr)
    {
        m_banner->SetActions ({ L"Show body" });
    }
    else if (depth == 0 && !isBrowse && m_banner->GetAction (0) != nullptr)
    {
        m_banner->SetActions ({});
    }

    m_isBrowseShown = isBrowse;

    //  Relabeled rather than replaced: this can run inside the button's own
    //  click.
    if (m_banner->GetAction (0) != nullptr)
    {
        m_banner->GetAction (0)->SetLabel (isBrowse ? L"Browse..." : level > 0 ? L"Show invocation" : L"Show body");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::ScrollTo
//
//  Leaves the view alone when the line is already on screen; otherwise puts
//  it a third of the way down. In a C file the line goes to the middle of
//  the view when it is off screen or within kEdgeLines of the top or bottom
//  edge, so the lines around it are in view as a program steps. A view that
//  has not been painted yet has not measured its text and cannot place the
//  line, so the scroll waits for FollowMarkedLine.
//
////////////////////////////////////////////////////////////////////////////////

void SourcePane::ScrollTo (int line)
{
    int   first    = m_view->GetFirstLineOfRow (GetRowOfLine (line));
    int   top      = m_view->GetTopLine();
    int   cap      = std::max (1, m_view->GetLineCap());
    bool  isOut    = first < top || first >= top + cap;
    bool  isNear   = m_isC && cap > 2 * kEdgeLines + 1 && (first < top + kEdgeLines || first >= top + cap - kEdgeLines);



    m_followPending = first < 0;

    if (first >= 0 && (isOut || isNear))
    {
        m_view->SetTopLine (std::max (0, m_isC ? first - (cap - 1) / 2 : first - cap / 3));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::FollowMarkedLine
//
//  Once a frame: brings the marked line into view if an earlier scroll could
//  not place it, as happens when the rows arrive before the view is laid out
//  or painted.
//
////////////////////////////////////////////////////////////////////////////////

void SourcePane::FollowMarkedLine()
{
    if (m_pendingTopLine > 0)
    {
        SetTopSourceLine (m_pendingTopLine, m_pendingCentered);
    }
    else if (m_followPending && m_rowsLine > 0)
    {
        ScrollTo (m_rowsLine);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::ShowLine
//
//  A line out of view is put in the middle of the view, once the rows are
//  laid out if they aren't yet.
//
////////////////////////////////////////////////////////////////////////////////

void SourcePane::ShowLine (int fileId, int line)
{
    int  row   = -1;
    int  start = 0;
    int  first = 0;
    int  top   = m_view->GetTopLine();
    int  cap   = std::max (1, m_view->GetLineCap());



    if (fileId != m_fileId || line <= 0)
    {
        return;
    }

    first = m_view->GetFirstLineOfRow (GetRowOfLine (line));

    if (first < 0 || first < top || first >= top + cap)
    {
        SetTopSourceLine (line, true);
    }

    //  The line's text is selected, after the marker and number cells.
    row = GetRowOfLine (line);

    if (row >= 0 && row < (int) m_view->GetRows().size() && m_view->GetRows()[(size_t) row].cells.size() > (size_t) SourceRows::kTextCell)
    {
        const DxuiTextView::Row  & each = m_view->GetRows()[(size_t) row];



        start = (int) (each.cells[0].size() + 1 + each.cells[1].size() + 1);
        m_view->Select ({ row, start }, { row, start + (int) each.cells[(size_t) SourceRows::kTextCell].size() });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::ShowArrowTarget
//
////////////////////////////////////////////////////////////////////////////////

bool SourcePane::ShowArrowTarget (bool isBranchedFrom)
{
    std::optional<int>  line;
    bool                isBelow = true;
    bool                hasEnds = false;



    if (m_state.has_value())
    {
        hasEnds = isBranchedFrom ? SourceLineLookup::GetArrowSource (*m_state, m_fileId, m_rowsLine, line, isBelow)
                                 : SourceLineLookup::GetArrowTarget (*m_state, m_fileId, m_rowsLine, line, isBelow);
    }

    if (!hasEnds || !line.has_value())
    {
        return false;
    }

    ScrollTo (*line);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::ShowMarkedLine
//
////////////////////////////////////////////////////////////////////////////////

void SourcePane::ShowMarkedLine()
{
    if (m_rowsLine > 0)
    {
        ScrollTo (m_rowsLine);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::GetLineAt
//
//  The 1-based line under a point, when a file with a line mapping is shown.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> SourcePane::GetLineAt (POINT atDip) const
{
    DxuiTextView::Position  at = m_view->HitTest (atDip);



    if (!m_state.has_value() || m_fileId < 0 || at.row < 0 || at.row >= (int) m_rowLines.size() || m_rowLines[(size_t) at.row] <= 0)
    {
        return std::nullopt;
    }

    return m_rowLines[(size_t) at.row];
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::GetColumn
//
////////////////////////////////////////////////////////////////////////////////

int SourcePane::GetColumn (const DxuiTextPosition & at) const
{
    int  start = 0;



    if (at.row < 0 || at.row >= (int) m_view->GetRows().size() || m_view->GetRows()[(size_t) at.row].cells.size() <= (size_t) SourceRows::kTextCell)
    {
        return -1;
    }

    for (int cell = 0; cell < SourceRows::kTextCell; cell++)
    {
        start += (int) m_view->GetRows()[(size_t) at.row].cells[(size_t) cell].size() + 1;
    }

    return std::max (at.offset - start, -1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::TryGetHeatTip
//
//  Over the gutter's heat band, on a line whose bytes have heat, or on a line
//  with no code that has a blend of the heat around it.
//
////////////////////////////////////////////////////////////////////////////////

bool SourcePane::TryGetHeatTip (POINT atDip, HeatStrip::Tip & tip, RECT & anchor) const
{
    DxuiTextView::Position           at    = m_view->HitTest (atDip);
    std::pair<Word, Word>            range;
    std::pair<int, int>              place;
    std::map<std::pair<int, int>, std::vector<std::pair<Word, Word>>>::const_iterator  more;
    bool                             isMore = false;
    int                              side   = 0;



    if (m_rowsHeatLevels == nullptr || !m_heatPalette.has_value() || !m_state.has_value() || m_state->lineRanges == nullptr || !m_view->IsInGutterBand (atDip) ||
        at.row < 0 || at.row >= (int) m_view->GetRows().size() || !m_view->GetRowSide (at.row, side) || side != 0)
    {
        return false;
    }

    anchor = RECT { atDip.x, atDip.y, atDip.x + 1, atDip.y + 1 };

    if (SourceRows::IsBlendRow (m_view->GetRows(), (size_t) at.row, m_fileId, *m_state->lineRanges))
    {
        tip.text = SourceRows::kpszNoCodeTip;
        return true;
    }

    if (!m_state->lineRanges->contains ({ m_fileId, at.row + 1 }) ||
        (m_state->unmatchedLines != nullptr && m_state->unmatchedLines->contains ({ m_fileId, at.row + 1 })))
    {
        return false;
    }

    place  = { m_fileId, at.row + 1 };
    more   = (m_state->lineMoreRanges != nullptr) ? m_state->lineMoreRanges->find (place) : std::map<std::pair<int, int>, std::vector<std::pair<Word, Word>>>::const_iterator();
    isMore = m_state->lineMoreRanges != nullptr && more != m_state->lineMoreRanges->end();
    range  = SourceRows::GetHottestRange (m_state->lineRanges->at (place), isMore ? &more->second : nullptr, *m_rowsHeatLevels, *m_heatPalette);
    tip    = HeatStrip::GetTip (*m_rowsHeatLevels, range.first, (size_t) (range.second - range.first) + 1, false);

    return !tip.text.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::GetAddressAt
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Word> SourcePane::GetAddressAt (POINT atDip) const
{
    std::optional<int>  line = GetLineAt (atDip);
    auto                map  = (m_state.has_value()) ? m_state->lineAddresses : nullptr;



    if (!line.has_value() || map == nullptr || !map->contains ({ m_fileId, *line }))
    {
        return std::nullopt;
    }

    return map->at ({ m_fileId, *line });
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::GetAddressAtOrBelow
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Word> SourcePane::GetAddressAtOrBelow (POINT atDip) const
{
    std::optional<int>  line = GetLineAt (atDip);
    auto                map  = (m_state.has_value()) ? m_state->lineAddresses : nullptr;
    auto                next = (map != nullptr && line.has_value()) ? map->lower_bound ({ m_fileId, *line }) : decltype (map->end())();



    if (!line.has_value() || map == nullptr || next == map->end() || next->first.first != m_fileId)
    {
        return std::nullopt;
    }

    return next->second;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::GetFocusLine
//
////////////////////////////////////////////////////////////////////////////////

int SourcePane::GetFocusLine() const
{
    int  row = m_view->GetFocusRow();



    return (row >= 0 && row < (int) m_rowLines.size()) ? m_rowLines[(size_t) row] : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::GetFocusAddress
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Word> SourcePane::GetFocusAddress() const
{
    auto  map  = (m_state.has_value()) ? m_state->lineAddresses : nullptr;
    int   line = GetFocusLine();



    if (m_fileId < 0 || line <= 0 || map == nullptr || !map->contains ({ m_fileId, line }))
    {
        return std::nullopt;
    }

    return map->at ({ m_fileId, line });
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::ToggleFocusBreakpoint
//
//  F9 on the line the keyboard is on, as a press on its margin, or on the
//  next line with code.
//
////////////////////////////////////////////////////////////////////////////////

bool SourcePane::ToggleFocusBreakpoint()
{
    int                 file = m_fileId;
    std::optional<int>  line = FindBreakpointLine (std::max (m_view->GetFocusRow(), 0));



    if (!line.has_value())
    {
        return false;
    }

    m_run ([this, file, at = *line] (CommandMode mode) { return *SourceLineLookup::GetToggleAction (*m_state, file, at, mode); });
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::OnDoubleClick
//
////////////////////////////////////////////////////////////////////////////////

void SourcePane::OnDoubleClick (POINT atDip)
{
    std::optional<int>  under = GetLineAt (atDip);
    std::optional<int>  line  = under.has_value() ? FindBreakpointLine (GetRowOfLine (*under)) : std::nullopt;
    int                 file  = m_fileId;



    //  The window builds the action at once, in the session's mode.
    if (line.has_value())
    {
        m_run ([this, file, at = *line] (CommandMode mode) { return *SourceLineLookup::GetToggleAction (*m_state, file, at, mode); });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::HasCode
//
//  Whether the debug file's line table maps a line of this file to an
//  address, or a Pascal listing's line has p-code, which is where a breakpoint
//  can go.
//
////////////////////////////////////////////////////////////////////////////////

bool SourcePane::HasCode (int line) const
{
    bool  hasAddress = m_state.has_value() && m_state->lineAddresses != nullptr && m_state->lineAddresses->contains ({ m_fileId, line });
    bool  hasPCode   = m_state.has_value() && m_state->pascalLines   != nullptr && m_state->pascalLines->contains   ({ m_fileId, line });



    return hasAddress || hasPCode;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::SetGutterHover
//
//  The gray breakpoint is on the line a press would set one on. Rows are
//  built again only when that line changes.
//
////////////////////////////////////////////////////////////////////////////////

bool SourcePane::SetGutterHover (POINT atDip)
{
    std::optional<int>  under = m_view->IsInGutter (atDip) ? GetLineAt (atDip) : std::nullopt;
    std::optional<int>  line  = under.has_value() ? FindBreakpointLine (GetRowOfLine (*under)) : std::nullopt;
    int                 hover = line.value_or (-1);



    if (hover == m_hoverLine)
    {
        return false;
    }

    m_hoverLine = hover;

    if (m_state.has_value())
    {
        Rebuild();
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::ClickGutter
//
//  A press anywhere on the margin is the margin's, so it doesn't start a
//  selection in the text. On a line with no code the breakpoint goes on the
//  next line that has some.
//
////////////////////////////////////////////////////////////////////////////////

bool SourcePane::ClickGutter (POINT atDip)
{
    std::optional<int>  under = GetLineAt (atDip);
    std::optional<int>  line  = under.has_value() ? FindBreakpointLine (GetRowOfLine (*under)) : std::nullopt;
    int                 file  = m_fileId;



    if (!m_view->IsInGutter (atDip))
    {
        return false;
    }

    if (line.has_value())
    {
        m_run ([this, file, at = *line] (CommandMode mode) { return *SourceLineLookup::GetToggleAction (*m_state, file, at, mode); });
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::TryGetLineBreakpoint
//
//  A line with an enabled breakpoint and a disabled one reads as the
//  enabled one, as its glyph does.
//
////////////////////////////////////////////////////////////////////////////////

bool SourcePane::TryGetLineBreakpoint (POINT atDip, int & line, std::optional<LineBreakpoint> & breakpoint) const
{
    std::optional<int>  at = GetLineAt (atDip);



    breakpoint.reset();

    if (!at.has_value() || !HasCode (*at))
    {
        return false;
    }

    line = *at;

    for (const std::tuple<int, int, int> & each : m_state->breakpointLines)
    {
        bool  isEnabled = !m_disabledIds.contains (std::get<2> (each));

        if (std::get<0> (each) == m_fileId && std::get<1> (each) == line && (!breakpoint.has_value() || (isEnabled && !breakpoint->isEnabled)))
        {
            breakpoint = LineBreakpoint { std::get<2> (each), isEnabled };
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::GetSetBreakpointAction
//
////////////////////////////////////////////////////////////////////////////////

std::optional<DebuggerAction> SourcePane::GetSetBreakpointAction (int line, CommandMode mode) const
{
    if (!HasCode (line))
    {
        return std::nullopt;
    }

    for (const DebugSourceFile & record : m_state->files)
    {
        if (record.id == m_fileId)
        {
            return BreakpointActions::GetSourceBreakpoint (record.name, line, mode);
        }
    }

    return std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::ShowDropped
//
//  A match is that record's text, with the warning its match calls for. No
//  match is plain text with no line mapping, until the PC needs another file.
//
////////////////////////////////////////////////////////////////////////////////

void SourcePane::ShowDropped (const SourceLookup & lookup, int recordIndex)
{
    if (!m_state.has_value())
    {
        return;
    }

    m_lines     = SourceRows::SplitLines (lookup.text);
    m_match     = lookup.match;
    m_isDropped = true;
    m_droppedAt = m_docFileId;
    m_fileId    = (recordIndex >= 0 && recordIndex < (int) m_state->files.size()) ? m_state->files[(size_t) recordIndex].id : -1;
    m_detected  = SourceSyntax::DetectAssembler (m_lines);
    m_listing   = SourceSyntax::DetectListing (m_lines);
    m_isC       = CLexer::IsCFile (lookup.path);
    m_isPascal  = false;
    m_rowsFileId = -2;

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::ShowLoose
//
////////////////////////////////////////////////////////////////////////////////

void SourcePane::ShowLoose (const std::wstring & path, const std::string & text, bool isSource)
{
    if (!m_state.has_value())
    {
        m_state = DebuggerViewSnapshot::SourceState();
    }

    m_lines         = SourceRows::SplitLines (text);
    m_match         = SourceMatch::NotFound;
    m_isDropped     = false;
    m_isLoose       = true;
    m_isLooseSource = isSource;
    m_fileId        = -1;
    m_foundPath     = path;
    m_detected      = SourceSyntax::DetectAssembler (m_lines);
    m_listing       = SourceSyntax::DetectListing (m_lines);
    m_isC           = CLexer::IsCFile (path);
    m_isPascal      = false;
    m_rowsFileId    = -2;

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::ShowLooseBanner
//
//  Relabeled rather than replaced, as the body button is: this can run inside
//  the button's own click.
//
////////////////////////////////////////////////////////////////////////////////

void SourcePane::ShowLooseBanner()
{
    m_banner->SetText (m_isLooseSource ? kpszNoSymbolsText : L"");

    if (!m_isLooseSource)
    {
        m_banner->SetActions ({});
    }
    else if (m_banner->GetAction (0) == nullptr)
    {
        m_banner->SetActions ({ kpszLoadSymbols });
    }
    else
    {
        m_banner->GetAction (0)->SetLabel (kpszLoadSymbols);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::ToggleBody
//
////////////////////////////////////////////////////////////////////////////////

void SourcePane::ToggleBody()
{
    if (!m_state.has_value() || m_state->depth == 0 || !m_onToggleBody)
    {
        return;
    }

    m_onToggleBody();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::GetShownFileId
//
////////////////////////////////////////////////////////////////////////////////

int SourcePane::GetShownFileId() const
{
    return SourceMacroPlaces::GetPlace (*m_state, SourceMacroPlaces::GetMacroLevel (*m_state, m_macroLevel)).first;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::GetShownLine
//
////////////////////////////////////////////////////////////////////////////////

int SourcePane::GetShownLine() const
{
    return SourceMacroPlaces::GetPlace (*m_state, SourceMacroPlaces::GetMacroLevel (*m_state, m_macroLevel)).second;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::TryGetCardLineRect
//
//  The rectangle is the whole row, with the gutter's breakpoint mark.
//
////////////////////////////////////////////////////////////////////////////////

bool SourcePane::TryGetCardLineRect (RECT & rect) const
{
    std::set<int>  lines;
    bool           isInView = false;



    if (!m_state.has_value() || m_isLoose)
    {
        return false;
    }

    for (const std::tuple<int, int, int> & each : m_state->breakpointLines)
    {
        if (std::get<0> (each) == m_fileId)
        {
            lines.insert (std::get<1> (each));
        }
    }

    for (int line : lines)
    {
        isInView = isInView || m_view->GetCellRectPx (GetRowOfLine (line), 0, rect);
    }

    if (!isInView && GetShownFileId() == m_fileId)
    {
        isInView = m_view->GetCellRectPx (GetRowOfLine (GetShownLine()), 0, rect);
    }

    if (isInView)
    {
        rect.left = m_view->GetBounds().left;
    }

    return isInView;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::GetFileName
//
////////////////////////////////////////////////////////////////////////////////

std::string SourcePane::GetFileName (int fileId) const
{
    for (const DebugSourceFile & record : m_state->files)
    {
        if (record.id == fileId)
        {
            return record.name;
        }
    }

    return m_isDropped ? std::string ("The dropped file") : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::GetBranchArrow
//
//  The PC's arrow is from the marked line to its target's, and the one of
//  the branch just taken from that branch's line to the marked line.
//
////////////////////////////////////////////////////////////////////////////////

bool SourcePane::GetBranchArrow (
    BranchArrow::Input  & input,
    Word                & goesTo,
    bool                & isTaken,
    bool                  isBranchedFrom) const
{
    std::optional<int>  line;
    bool                isBelow = true;
    bool                hasEnds = false;



    if (!IsActive() || !m_view->IsVisible())
    {
        return false;
    }

    hasEnds = isBranchedFrom ? SourceLineLookup::GetArrowSource (*m_state, m_fileId, m_rowsLine, line, isBelow)
                             : SourceLineLookup::GetArrowTarget (*m_state, m_fileId, m_rowsLine, line, isBelow);

    if (!hasEnds)
    {
        return false;
    }

    if (isBranchedFrom)
    {
        goesTo  = *m_state->branchedFrom;
        isTaken = true;
        return PlaceArrow (line, m_rowsLine, isBelow, input);
    }

    goesTo  = *m_state->pcTarget;
    isTaken = m_state->isPcTargetTaken;
    return PlaceArrow (m_rowsLine, line, isBelow, input);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::PlaceArrow
//
//  The arrow runs along the left of the source text, from one line to the
//  other. An end out of view, or in no line of this file, runs the line to
//  that edge of the lines: a source enters from the edge away from the
//  target. With both ends beyond the same edge there is no arrow.
//
////////////////////////////////////////////////////////////////////////////////

bool SourcePane::PlaceArrow (
    std::optional<int>    sourceLine,
    std::optional<int>    targetLine,
    bool                  isBelow,
    BranchArrow::Input  & input) const
{
    static constexpr int  s_kTextCell = 2;
    int                   row         = GetRowOfLine (m_rowsLine);
    int                   sourceSide  = isBelow ? -1 : 1;
    int                   targetSide  = isBelow ? 1 : -1;
    float                 x           = 0.0f;
    float                 y           = 0.0f;
    float                 top         = 0.0f;
    float                 bottom      = 0.0f;
    float                 scale       = 1.0f;
    RECT                  bounds      = {};



    if (!m_view->GetCellLeftPx (row, s_kTextCell, input.mnemonicX))
    {
        return false;
    }

    if (sourceLine.has_value())
    {
        (void) m_view->GetRowSide (GetRowOfLine (*sourceLine), sourceSide);
    }

    if (targetLine.has_value())
    {
        (void) m_view->GetRowSide (GetRowOfLine (*targetLine), targetSide);
    }

    if (sourceSide != 0 && sourceSide == targetSide)
    {
        return false;
    }

    bounds = m_view->GetBounds();
    scale  = m_view->GetPxPerDip();

    m_view->GetLinesSpanPx (top, bottom);

    input.isTargetBelow = isBelow;
    input.edgeY         = isBelow ? bottom : top;
    input.sourceEdgeY   = isBelow ? top : bottom;
    input.marginPx      = SourceRows::kArrowMarginDip * scale;
    input.stubPx       *= scale;
    input.radiusPx     *= scale;
    input.headPx       *= scale;
    input.slopPx       *= scale;

    if (sourceLine.has_value() && m_view->GetCellAnchorPx (GetRowOfLine (*sourceLine), s_kTextCell, x, y))
    {
        input.sourceY = y;
    }

    if (targetLine.has_value() && m_view->GetCellAnchorPx (GetRowOfLine (*targetLine), s_kTextCell, x, y))
    {
        input.targetY = y;
    }

    return input.mnemonicX - input.marginPx - input.stubPx >= (float) bounds.left;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::IsOverArrowLanes
//
//  The lanes span the arrow's distance left of the text, with a second
//  arrow a lane further out.
//
////////////////////////////////////////////////////////////////////////////////

bool SourcePane::IsOverArrowLanes (POINT atDip) const
{
    const float              kLanesDip = SourceRows::kArrowMarginDip + BranchArrow::Input().stubPx + DisassemblyCells::kArrowLaneDip;
    DxuiTextView::Position   at        = m_view->HitTest (atDip);
    int                      side      = 0;
    float                    x         = 0.0f;



    if (!DxuiDockSite::Contains (m_view->GetBounds(), atDip) || at.row < 0 || at.row >= (int) m_view->GetRows().size() ||
        !m_view->GetRowSide (at.row, side) || side != 0 || !m_view->GetCellLeftPx (at.row, SourceRows::kTextCell, x))
    {
        return false;
    }

    return (float) atDip.x >= x - kLanesDip * m_view->GetPxPerDip() && (float) atDip.x < x;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::FindSymbolAt
//
//  The symbol under a point, in the text cell after the marker and number.
//
////////////////////////////////////////////////////////////////////////////////

const SymbolInfo * SourcePane::FindSymbolAt (POINT atDip, const std::vector<SymbolInfo> & symbols) const
{
    DxuiTextView::Position     at    = m_view->HitTest (atDip);
    const DxuiTextView::Row  * row   = nullptr;
    int                        start = 0;
    int                        word  = 0;



    if (at.row < 0 || at.row >= (int) m_view->GetRows().size())
    {
        return nullptr;
    }

    row = &m_view->GetRows()[(size_t) at.row];

    if (row->cells.size() <= (size_t) SourceRows::kTextCell)
    {
        return nullptr;
    }

    start = (int) (row->cells[0].size() + 1 + row->cells[1].size() + 1);

    if (at.offset < start || at.offset > start + (int) row->cells[(size_t) SourceRows::kTextCell].size())
    {
        return nullptr;
    }

    return SourceLineText::FindSymbolAt (row->cells[(size_t) SourceRows::kTextCell], at.offset - start, symbols, word);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::GetWordAt
//
////////////////////////////////////////////////////////////////////////////////

bool SourcePane::TryGetCursor (int & line, int & column) const
{
    int                        focus = m_view->GetFocusRow();
    DxuiTextView::Position     caret = m_view->GetCaret();
    const DxuiTextView::Row  * row   = nullptr;
    int                        start = 0;



    if (focus < 0 || focus >= (int) m_rowLines.size() || focus >= (int) m_view->GetRows().size() || m_rowLines[(size_t) focus] <= 0)
    {
        return false;
    }

    row    = &m_view->GetRows()[(size_t) focus];
    line   = m_rowLines[(size_t) focus];
    column = 1;

    if (caret.row == focus && row->cells.size() > (size_t) SourceRows::kTextCell)
    {
        start  = (int) (row->cells[0].size() + 1 + row->cells[1].size() + 1);
        column = (std::max) (1, caret.offset - start + 1);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::GetWordAt
//
////////////////////////////////////////////////////////////////////////////////

std::wstring SourcePane::GetWordAt (POINT atDip) const
{
    std::wstring  text;
    int           ch = 0;



    return TryGetTextAt (atDip, text, ch) ? SourceLineText::GetWordAt (text, ch) : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::GetCExpressionAt
//
////////////////////////////////////////////////////////////////////////////////

std::wstring SourcePane::GetCExpressionAt (POINT atDip) const
{
    std::wstring  text;
    int           ch = 0;



    return TryGetTextAt (atDip, text, ch) ? SourceLineText::GetCExpressionAt (text, ch) : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::TryGetTextAt
//
//  The text cell of the row under a point, after the marker and number, and
//  the character in it; false off the text cell.
//
////////////////////////////////////////////////////////////////////////////////

bool SourcePane::TryGetTextAt (POINT atDip, std::wstring & text, int & ch) const
{
    DxuiTextView::Position     at    = m_view->HitTest (atDip);
    const DxuiTextView::Row  * row   = nullptr;
    int                        start = 0;



    if (at.row < 0 || at.row >= (int) m_view->GetRows().size())
    {
        return false;
    }

    row = &m_view->GetRows()[(size_t) at.row];

    if (row->cells.size() <= (size_t) SourceRows::kTextCell)
    {
        return false;
    }

    start = (int) (row->cells[0].size() + 1 + row->cells[1].size() + 1);

    if (at.offset < start || at.offset > start + (int) row->cells[(size_t) SourceRows::kTextCell].size())
    {
        return false;
    }

    text = row->cells[(size_t) SourceRows::kTextCell];
    ch   = at.offset - start;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::FindMacroLine
//
//  The line of each row is in m_rowLines, since the number cell is blank
//  while line numbers are off.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> SourcePane::FindMacroLine (const std::wstring & name) const
{
    const std::vector<DxuiTextView::Row>  & rows = m_view->GetRows();



    if (name.empty())
    {
        return std::nullopt;
    }

    for (size_t i = 0; i < rows.size() && i < m_rowLines.size(); i++)
    {
        if (rows[i].cells.size() > (size_t) SourceRows::kTextCell && m_rowLines[i] > 0 &&
            SourceLineText::IsMacroDefinition (rows[i].cells[(size_t) SourceRows::kTextCell], name))
        {
            return m_rowLines[i];
        }
    }

    return std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::TryGetSymbolTip
//
//  The symbol under the pointer, in the text cell after the marker and number.
//
////////////////////////////////////////////////////////////////////////////////

bool SourcePane::TryGetSymbolTip (POINT atDip, const std::vector<SymbolInfo> & symbols, std::wstring & text, RECT & anchor,
                                  const SymbolInfo ** found) const
{
    DxuiTextView::Position     at    = m_view->HitTest (atDip);
    const DxuiTextView::Row  * row   = nullptr;
    int                        start = 0;



    if (at.row < 0 || at.row >= (int) m_view->GetRows().size())
    {
        return false;
    }

    row = &m_view->GetRows()[(size_t) at.row];

    if (row->cells.size() <= (size_t) SourceRows::kTextCell)
    {
        return false;
    }

    start = (int) (row->cells[0].size() + 1 + row->cells[1].size() + 1);

    if (at.offset < start || at.offset > start + (int) row->cells[(size_t) SourceRows::kTextCell].size() ||
        !SourceLineText::TryGetSymbolText (row->cells[(size_t) SourceRows::kTextCell], at.offset - start, symbols, text, found))
    {
        return false;
    }

    anchor = RECT { atDip.x, atDip.y, atDip.x + 1, atDip.y + 1 };
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::IsOperandSymbolAt
//
//  The word under the pointer, in the text cell after the marker and number,
//  against the operand's symbol of the code past the line's label.
//
////////////////////////////////////////////////////////////////////////////////

bool SourcePane::IsOperandSymbolAt (POINT atDip, const std::vector<SymbolInfo> & symbols) const
{
    DxuiTextView::Position     at    = m_view->HitTest (atDip);
    const DxuiTextView::Row  * row   = nullptr;
    int                        start = 0;



    if (at.row < 0 || at.row >= (int) m_view->GetRows().size())
    {
        return false;
    }

    row = &m_view->GetRows()[(size_t) at.row];

    if (row->cells.size() <= (size_t) SourceRows::kTextCell)
    {
        return false;
    }

    start = (int) (row->cells[0].size() + 1 + row->cells[1].size() + 1);

    return at.offset >= start && at.offset <= start + (int) row->cells[(size_t) SourceRows::kTextCell].size() &&
           SourceLineText::IsOperandSymbolAt (row->cells[(size_t) SourceRows::kTextCell], SourceLineText::FindCodeStart (row->cells[(size_t) SourceRows::kTextCell]), at.offset - start, symbols);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::GetRowOfLine
//
//  The row a 1-based source line is on, or -1 when no row shows it.
//
////////////////////////////////////////////////////////////////////////////////

int SourcePane::GetRowOfLine (int line) const
{
    auto  found = std::find (m_rowLines.begin(), m_rowLines.end(), line);



    if (line <= 0 || found == m_rowLines.end())
    {
        return -1;
    }

    return (int) (found - m_rowLines.begin());
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane::FindBreakpointLine
//
//  The line on a row that can take a breakpoint, or the first such line on
//  the rows after it, as in Visual Studio: a declaration, comment or blank
//  line moves the breakpoint to the code that follows. None for a row of -1.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> SourcePane::FindBreakpointLine (int row) const
{
    std::optional<int>  found;



    for (int at = row; at >= 0 && at < (int) m_rowLines.size() && !found.has_value() && m_state.has_value(); at++)
    {
        int  line = m_rowLines[(size_t) at];



        if (line > 0 && HasCode (line) && SourceLineLookup::GetToggleAction (*m_state, m_fileId, line, CommandMode::AppleWin).has_value())
        {
            found = line;
        }
    }

    return found;
}