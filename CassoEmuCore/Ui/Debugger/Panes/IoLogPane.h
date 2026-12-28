#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/EventLogPane.h"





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
        kSince,
        kAddress,
        kSlot,
        kSource,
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
    }

    bool  IsVideo      () const { return m_isVideo; }

    //  On an Apple ///, each row's event text ends with the function of its
    //  address, "Speaker toggle".
    void  SetIsApple3  (bool isApple3) { m_isApple3 = isApple3; }

    void  SetLaneShown (Lane lane, bool isShown);
    bool  IsLaneShown  (Lane lane) const { return m_lanes[lane]; }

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
    ColumnSpecs              GetColumnSpecs () const override;
    void                     PrepareView    (const std::vector<Row> & rows, size_t from) override;
    bool                     Matches        (const Row & row, size_t index) const override;
    IEventLogFilter::Kind    GetFilterKind  (size_t column) const override { return (column == kSlot || column == kSource) ? IEventLogFilter::Kind::Values : (column >= kFrame && column <= kAddress) ? IEventLogFilter::Kind::Compare : EventLogPane::GetFilterKind (column); }
    void                     MakeCells      (const Row & row, Cells & out) const override;
    size_t                   GetLabelColumn () const override { return kSource; }
    size_t                   GetTextColumn  () const override { return kEvent; }
    std::optional<uint64_t>  GetSortNumber  (const Row & row, size_t index, size_t column) const override;
    std::optional<uint64_t>  GetFilterKey   (const Row & row, size_t column) const override;

private:
    //  The version of the headings the saved options were written with: 2
    //  from Scanline and Line cycle on, 3 from Slot on, and 4 from the chips
    //  in Source on.
    static constexpr int  kHeadingsVersion     = 4;
    static constexpr int  kSlotHeadingsVersion = 3;
    static constexpr int  kChipHeadingsVersion = 4;

    bool                          m_isVideo  = false;
    bool                          m_isApple3 = false;
    std::array<bool, kLaneCount>  m_lanes    = { true, true, true, true };

    //  For each row, the cycles since the last entry of the same.
    std::vector<std::optional<uint64_t>>  m_since;
};
