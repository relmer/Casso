#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/EventLogPane.h"
#include "Ui/Debugger/Panes/SoundLogGrouper.h"
#include "Ui/Debugger/Panes/VideoLogRuns.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogPane
//
//  The video log or the sound log (FR-198), as VIDEOLOG and SOUNDLOG list
//  them, a row an entry: the cycle; for a video switch the frame it fell in,
//  where the beam was, and the modes it turned on and off; for a speaker
//  toggle or a Mockingboard register write the cycles since the last of the
//  same, the speaker's or the board's, the board's slot, and what was
//  written. Every column
//  either log has is in both, the ones that log does not use hidden to
//  start with.
//
//  The video log also has the instruction that made each change, the mode
//  that results and the beam's place in words. A change that repeats in every
//  frame at the same place is one row with the count of frames, which opens
//  to the rest. The reads a program times itself by have rows while they are
//  turned on.
//
//  The sound log's filter is by source: the speaker, the boards' 6522s, and
//  their AY-3-8910s.
//
////////////////////////////////////////////////////////////////////////////////

class IoLogPane : public EventLogPane<IoEvent>
{
public:
    enum Column : size_t
    {
        kTime,
        kCycle,
        kFrame,
        kLine,
        kHorizontal,
        kBeam,
        kSince,
        kAddress,
        kSlot,
        kSource,
        kPc,
        kInstruction,
        kRepeats,
        kMode,
        kEvent,
        kColumnCount,
    };

    enum Lane : size_t
    {
        kSpeaker,
        kVia,
        kAy,
        kSpeech,
        kLaneCount,
    };

    IoLogPane (DxuiListView * list, RequestFn request, bool isVideo) :
        EventLogPane (list, std::move (request)),
        m_isVideo    (isVideo)
    {
        if (!isVideo)
        {
            SetGrouper (std::make_unique<SoundLogGrouper>());
        }
    }

    bool  IsVideo      () const { return m_isVideo; }

    //  On an Apple ///, each row's event text ends with the function of its
    //  address, "Speaker toggle".
    void  SetIsApple3  (bool isApple3) { m_isApple3 = isApple3; }
    //  The sound log's entries as sounds; null in the video log.
    const SoundLogGrouper *  GetSounds () const { return m_isVideo ? nullptr : static_cast<const SoundLogGrouper *> (GetGrouper()); }

    void  SetLaneShown (Lane lane, bool isShown);
    bool  IsLaneShown  (Lane lane) const { return m_lanes[lane]; }

    //  Every repeat of a change in the list, apart from the rows opened one by
    //  one; and the reads of the VBL switch and the floating bus.
    void  SetRepeatsShown (bool isShown);
    bool  IsRepeatsShown  () const { return m_isRepeatsShown; }
    void  SetReadsShown   (bool isShown);
    bool  IsReadsShown    () const { return m_isReadsShown; }

    //  Opens or closes the row of a change that repeats, by its place in the
    //  view.
    void  OpenRepeats     (int viewRow, bool isOpen);
    bool  HasRepeats      () const { return m_runs.HasRepeats(); }

    //  Whether the count of a row already in the list changed since the last
    //  call.
    bool  TakeCountChange () { return std::exchange (m_isCountChanged, false); }

    //  The function that returns the symbol at or before an address, or an
    //  empty string.
    using SymbolFn = std::function<std::wstring (Word address)>;
    void  SetSymbolFn     (SymbolFn symbol) { m_symbol = std::move (symbol); }

    //  The filters and columns as text for the preferences, and back.
    std::string   GetOptionsText () const;
    void          SetOptionsText (const std::string & text);

    //  Filters saved before the Slot column are moved to their columns.
    void          SetFilterText  (const std::string & options) override;

    static const wchar_t *  GetLaneLabel (Lane lane);
    static Lane             GetLane      (const IoEvent & event);

    //  The cycles since the last entry of the same, for the row at index;
    //  none for the first after a stretch that can't be rebuilt, and for a
    //  video switch.
    std::optional<uint64_t>  GetSince (size_t index) const;

protected:
    ColumnSpecs                               GetColumnSpecs        () const override;
    void                                      PrepareView           (const std::vector<Row> & rows, size_t from) override;
    size_t                                    GetGroupFirst         (size_t index) const override;
    size_t                                    GetGroupLast          (size_t first) const override;
    bool                                      IsGroupOpen           (size_t first) const override;
    void                                      ClearGroupCells       (Cells & out) const override;
    size_t                                    GetLastEntry          (size_t index) const override;
    bool                                      HasOpenGroups         () const override { return m_isVideo ? !m_opened.empty() : EventLogPane::HasOpenGroups(); }
    bool                                      Matches               (const Row & row, size_t index) const override;
    IEventLogFilter::Kind                     GetFilterKind         (size_t column) const override;
    void                                      MakeCells             (const Row & row, Cells & out) const override;
    size_t                                    GetLabelColumn        () const override { return m_isVideo ? kEvent : kSource; }
    size_t                                    GetTextColumn         () const override { return kEvent; }
    std::optional<std::pair<size_t, size_t>>  GetInstructionColumns () const override { return std::pair<size_t, size_t> (kPc, kInstruction); }
    std::optional<uint64_t>                   GetSortNumber         (const Row & row, size_t index, size_t column) const override;
    std::optional<uint64_t>                   GetFilterKey          (const Row & row, size_t column) const override;

private:
    //  The version of the headings the saved options were written with: 2
    //  from Scanline and Line cycle on, 3 from Slot on, and 4 from the chips
    //  in Source on, 5 from the video log's four added columns on, and 6 from
    //  Instruction in the sound log on.
    static constexpr int  kHeadingsVersion      = 7;
    static constexpr int  kSlotHeadingsVersion  = 3;
    static constexpr int  kChipHeadingsVersion  = 4;
    static constexpr int  kVideoHeadingsVersion = 5;
    static constexpr int  kSoundHeadingsVersion = 6;
    static constexpr int  kPcHeadingsVersion    = 7;

    //  Where the Slot column was before the Beam column.
    static constexpr size_t  kFirstSlotColumn = 7;

    static bool   IsVideoEvent      (const IoEvent & event);
    void          MakeVideoCells    (const Row & row, size_t index, Cells & out) const;
    void          MakeRepeatsCell   (size_t index, Cells & out) const;

    bool                          m_isVideo  = false;
    bool                          m_isApple3 = false;
    std::array<bool, kLaneCount>  m_lanes    = { true, true, true, true };

    //  For each row, the cycles since the last entry of the same.
    std::vector<std::optional<uint64_t>>  m_since;

    //  The video log's repeats, and the rows of them opened, each by the
    //  position of its first row.
    VideoLogRuns        m_runs;
    std::set<uint64_t>  m_opened;
    bool                m_isRepeatsShown = false;
    bool                m_isReadsShown   = false;
    bool                m_isCountChanged = false;
    SymbolFn            m_symbol;
};
