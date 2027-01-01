#pragma once

#include "Debugger/TraceRowText.h"
#include "Ui/Debugger/DebuggerTextColors.h"
#include "Ui/Debugger/DebuggerViewState.h"
#include "Ui/Debugger/KeyHintLine.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TracePane
//
//  The instruction trace (FR-047): a list with one row per retained entry,
//  ending at the newest, that can scroll to any of them.
//
//  THE LIST HAS EVERY ROW; THE SNAPSHOT HOLDS A WINDOW OF THEM. The list is
//  virtual, so it asks this pane for the rows on screen only, and those come
//  from the window of entries the CPU thread last read. When the rows on
//  screen leave that window, the pane asks for a read around them; at the
//  end of the list it asks to follow the newest instead. Until a read
//  arrives, rows outside the window are blank.
//
//  While the machine is stopped with tracing on, the instructions it runs
//  next follow the last entry, with "next" for cycles and no registers;
//  the first, the PC's, has the PC's marker and row color.
//
//  The window owns the list as a child control; the pane holds a pointer to
//  it.
//
////////////////////////////////////////////////////////////////////////////////

class TracePane
{
public:
    //  Where to read from: an entry, or the newest when empty.
    using MoveFn = std::function<void (std::optional<uint64_t> first)>;

    TracePane (DxuiListView * list, MoveFn move) : m_list (list), m_move (std::move (move)) {}

    TracePane (const TracePane &)             = delete;
    TracePane & operator= (const TracePane &) = delete;

    DxuiListView *  GetList () const { return m_list; }

    //  What a key pressed in the pane does.
    enum class KeyAction
    {
        None,
        StepInto,
        StepOver,
        StepOut,
        Run,
        ToggleTrace,
        ToggleBytes,
        ChooseColumns,
        ToggleSkip,
        Save,
    };

    static KeyAction                       GetKeyAction (WPARAM vk, bool ctrl, bool alt, bool shift);
    static std::vector<KeyHintLine::Pair>  GetKeyPairs  (bool isSkipping = false);
    static std::wstring                    GetKeyHint   ();

    void  ToggleBytes    ();
    void  SetHasBanks    (bool hasBanks);

    //  Casso's columns: which are visible, and their order. GSSquared's are
    //  fixed. The saved ones have the choices for a machine with a Z80 too,
    //  which SetTraceColumns doesn't change on any other machine.
    void                  SetTraceColumns (const TraceColumns & columns);
    const TraceColumns &  GetTraceColumns () const { return m_columns; }
    const TraceColumns &  GetSavedColumns () const { return m_savedColumns; }

    //  Whether the machine has a Z80, and with it the columns for one.
    void                  SetHasZ80 (bool hasZ80);
    bool                  HasZ80    () const { return m_hasZ80; }

    void  SetColors      (const DebuggerTextColors::Set & colors) { m_colors = colors; }
    void  SetPcStyle     (std::shared_ptr<const DxuiIconImage> marker, uint32_t rowArgb);

    //  The row color of the trace marks' rows, whose first cell also reads
    //  "Start" or "End".
    void  SetMarkRowArgb  (uint32_t argb, uint32_t wordArgb) { m_markRowArgb = argb; m_markWord = wordArgb; }
    void  SetStopIcon     (const std::shared_ptr<const DxuiIconImage> & icon);
    void  SetAtBreakpoint (bool isAtBreakpoint) { m_isAtBreakpoint = isAtBreakpoint; }

    //  The row of the stop line between the history and the next rows, or
    //  -1 for none.
    void      ProvideRow  (int row, std::vector<DxuiListView::Cell> & out) const;

    //  The address of a row's instruction, none for a row not read yet.
    std::optional<Word>  GetRowPc (int row) const;

    //  The processor of a row's instruction, the 6502 for a row not read yet.
    DebugProcessor  GetRowProcessor (int row) const;

    //  The cycle of a row's instruction, none for a row not read yet or one
    //  of the instructions after the trace's newest.
    std::optional<uint64_t>  GetRowCycle (int row) const;

    //  The entry of a row, null for a row not read yet or one of the
    //  instructions after the trace's newest.
    const TraceRecord     *  GetRowRecord (int row) const;

    //  The newest rows, with none selected.
    void  GoToNewest ();

    //  A row's address, bytes, label and instruction in the disassembly's
    //  colors; the cycles in the muted one.
    static void  AddColors      (std::vector<DxuiListView::Cell> & row, TraceLayout layout, const DebuggerTextColors::Set & colors);
    bool         IsShowingBytes () const { return m_layout == TraceLayout::GSSquared ? m_showGsBytes : m_columns.IsShown (TraceColumn::Bytes); }

    //  Casso's columns, or GSSquared's for its command mode. A change
    //  redraws every row in the new columns. Each layout has a separate Bytes
    //  setting: on at first for Casso's, off for GSSquared's, as in GSSquared.
    void         SetLayout (TraceLayout layout);
    TraceLayout  GetLayout () const { return m_layout; }

    void  Configure    ();
    void  Apply        (const DebuggerViewSnapshot::TraceState & trace);
    void  FollowScroll ();

    //  What to ask for when rows top to top + visible are on screen and the
    //  window holds held entries from first: kFollowEnd at the end of the
    //  list, an entry a little above top when the rows leave the window, and
    //  nothing when the window holds them.
    static constexpr uint64_t  kFollowEnd = UINT64_MAX;

    static std::optional<uint64_t>  GetReadStartFor (uint64_t first, uint64_t held, uint64_t top, int visible, bool isAtEnd);

private:
    //  Rows kept above the ones on screen when a new read is asked for, so a
    //  short scroll back does not ask again.
    static constexpr uint64_t  kLeadRows = 16;

    void    SetColumns     ();
    void    ApplyColumns   ();
    size_t  GetFirstColumn () const;

    static bool  HasRebuildingEntry  (const std::vector<TraceRecord> & entries);
    bool         AreVisibleRowsReady () const;

    //  The interrupt marks at the end of a row's cell in the mark column, in
    //  the annotation color.
    void  AddMarkColor (const TraceRecord & record, DxuiListView::Cell & cell) const;

    DxuiListView                          * m_list           = nullptr;
    MoveFn                                  m_move;
    uint64_t                                m_first          = 0;
    uint64_t                                m_total          = 0;
    std::vector<TraceRecord>                m_entries;
    std::vector<TraceRecord>                m_next;
    TraceColumns                            m_columns;
    TraceColumns                            m_savedColumns   = TraceColumns::GetDefault (true);
    bool                                    m_hasZ80         = false;
    size_t                                  m_markColumn     = TraceRowText::kCassoAccessColumn;
    bool                                    m_showGsBytes    = false;
    bool                                    m_hasBanks       = false;
    TraceLayout                             m_layout         = TraceLayout::Casso;
    std::optional<uint64_t>                 m_requested      = kFollowEnd;
    DebuggerTextColors::Set                 m_colors;
    std::shared_ptr<const DxuiIconImage>    m_pcMarker;
    std::shared_ptr<const DxuiIconImage>    m_blankMarker;   // the marker's size, clear: every other row's, so every row's text starts where the PC's does
    uint32_t                                m_pcRowArgb      = 0;
    uint32_t                                m_markRowArgb    = 0;
    uint32_t                                m_markWord       = 0;   // the Start and End words' color
    std::shared_ptr<const DxuiIconImage>    m_stopIcon;   // the PC's row at a breakpoint
    bool                                    m_isAtBreakpoint = false;
    std::optional<uint64_t>                 m_markStart;
    std::optional<uint64_t>                 m_markEnd;
};
