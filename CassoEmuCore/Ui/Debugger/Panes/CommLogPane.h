#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/EventLogPane.h"
#include "Ui/Debugger/Panes/SerialLogRuns.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogPane
//
//  The serial log's or the network log's data view: a row for each run of
//  bytes a serial port sent, received or lost (SerialLogRuns), or each send
//  and receive of a socket, with the port or socket, the direction, the
//  length, and the bytes as text and in hex. The network log also lists each
//  register write, command, state and DHCP message; the serial log's settings
//  and lines are in its graph alone. The pane's options have the columns and
//  the graph's visible lanes.
//
////////////////////////////////////////////////////////////////////////////////

class CommLogPane : public EventLogPane<IoEvent>
{
public:
    enum Column : size_t
    {
        kTime,
        kCycle,
        kPort,
        kDirection,
        kLength,
        kText,
        kHex,
        kColumnCount,
    };

    static constexpr size_t  kMaxHexBytes = 64;

    CommLogPane (DxuiListView * list, RequestFn request, bool isNetwork);

    bool  IsNetwork () const { return m_isNetwork; }

    void                       SetLaneShown  (size_t lane, bool isShown);
    bool                       IsLaneShown   (size_t lane) const { return lane < m_lanes.size() && m_lanes[lane]; }
    const std::vector<bool>  & GetLanesShown () const { return m_lanes; }

    std::string   GetOptionsText () const;
    void          SetOptionsText (const std::string & text);

    //  A row's bytes as hex, at most kMaxHexBytes with a count of the rest,
    //  and as text, a dot for each byte that is not printable ASCII. A serial
    //  row's text ignores the high bit, which Apple firmware sets in text.
    static std::wstring  FormatHex        (std::span<const Byte> bytes);
    static std::wstring  FormatText       (std::span<const Byte> bytes);
    static std::wstring  FormatSerialText (std::span<const Byte> bytes);

    static bool  IsDataRow (const IoEvent & event);

    //  What a row's Direction or Event column has.
    static const wchar_t *  GetEventName (const IoEvent & event);

protected:
    ColumnSpecs              GetColumnSpecs  () const override;
    void                     PrepareView     (const std::vector<Row> & rows, size_t from) override;
    size_t                   GetSettledCount (const std::vector<Row> & rows, size_t count) const override;
    bool                     Matches         (const Row & row, size_t index) const override;
    IEventLogFilter::Kind    GetFilterKind   (size_t column) const override { return (column == kPort || column == kDirection) ? IEventLogFilter::Kind::Values : (column == kLength) ? IEventLogFilter::Kind::Compare : EventLogPane::GetFilterKind (column); }
    void                     MakeCells       (const Row & row, Cells & out) const override;
    size_t                   GetLabelColumn  () const override { return kPort; }
    size_t                   GetTextColumn   () const override { return kHex; }
    std::optional<uint64_t>  GetFilterKey    (const Row & row, size_t column) const override;

private:
    std::vector<Byte>  GetRunBytes (const Row & row) const;

    bool               m_isNetwork = false;
    std::vector<bool>  m_lanes;
    SerialLogRuns      m_runs;
};
