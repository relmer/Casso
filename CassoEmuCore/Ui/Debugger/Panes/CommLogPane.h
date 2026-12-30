#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/EventLogPane.h"
#include "Ui/Debugger/Panes/SerialLogRuns.h"
#include "Ui/Debugger/Panes/SerialModemLines.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CommLogPane
//
//  The serial log's or the network log's data view: a row for each run of
//  bytes a serial port sent or that arrived at it (SerialLogRuns), or each send
//  and receive of a socket, with the port or socket, the direction, the
//  length, and the first of the bytes as text. The network log also lists
//  each register write, command, state and DHCP message; the serial log's
//  settings and lines are in its graph alone. The pane's options have the columns and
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
        kColumnCount,
    };

    static constexpr size_t  kPreviewBytes = 64;

    using ColorFn = std::function<uint32_t ()>;

    CommLogPane (DxuiListView * list, RequestFn request, bool isNetwork);

    bool  IsNetwork () const { return m_isNetwork; }

    void                       SetLaneShown  (size_t lane, bool isShown);
    bool                       IsLaneShown   (size_t lane) const { return lane < m_lanes.size() && m_lanes[lane]; }
    const std::vector<bool>  & GetLanesShown () const { return m_lanes; }

    //  Whether a modem's commands and its replies are listed.
    void                       SetModemLinesShown (bool isShown) { m_isModemLinesShown = isShown; MarkDirty(); }
    bool                       IsModemLinesShown  () const       { return m_isModemLinesShown; }

    //  The function that returns the color of a modem's commands and replies.
    void                       SetModemColorFn (ColorFn color) { m_modemColor = std::move (color); }

    //  The rows of the bytes of the file transfer's frame a row is in, and the
    //  part of the frame each is. Empty for a row that is in none.
    void                       GetFrameParts (size_t row, std::vector<size_t> & outRows, std::vector<ITransferFrame::Part> & outParts) const;

    std::string   GetOptionsText () const;
    void          SetOptionsText (const std::string & text);

    //  The rows a listed row has the bytes of: a serial run's, or the row
    //  itself; and the listed row a row's bytes are in.
    void                       GetDataRows        (size_t row, std::vector<size_t> & outRows) const;
    size_t                     GetListedRow       (size_t row) const { return m_isNetwork ? GetListedIndex (row) : m_runs.GetFirst (row); }

    //  The rows before the first run that newer bytes can extend.
    size_t                     GetSettledRowCount () const { return m_isNetwork ? GetRows().GetRows().size() : m_runs.GetSettledCount(); }

    using EventLogPane::GetShownBefore;

    //  A row's bytes as text, a dot for each byte that is not printable
    //  ASCII, at most kPreviewBytes with an ellipsis for the rest. A serial
    //  row's text ignores the high bit, which Apple firmware sets in text.
    static std::wstring  FormatText       (std::span<const Byte> bytes);
    static std::wstring  FormatSerialText (std::span<const Byte> bytes);

    //  A serial run's text. `frame` is what it is in a file transfer, or null.
    static std::wstring  FormatRun        (std::span<const Byte> bytes, const TransferContext * frame);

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
    size_t                   GetLastEntry    (size_t index) const override;
    size_t                   GetLabelColumn  () const override { return kPort; }
    size_t                   GetTextColumn   () const override { return kText; }
    std::optional<uint64_t>  GetFilterKey    (const Row & row, size_t column) const override;
    std::wstring             GetFilterValue  (const Row & row, size_t column, const Cells & cells) const override;

private:
    std::vector<Byte>  GetRunBytes      (const Row & row) const;
    size_t             GetIndex         (const Row & row) const { return static_cast<size_t> (&row - GetRows().GetRows().data()); }
    bool               IsModemLine      (const Row & row) const;
    void               SetDirectionCell (const Row & row, Cells & out) const;

    static bool        IsSerialArrival  (const IoEvent & event) { return event.kind == IoEventKind::SerialReceived || event.kind == IoEventKind::SerialOverrun; }

    bool               m_isNetwork         = false;
    std::vector<bool>  m_lanes;
    SerialLogRuns      m_runs;
    SerialModemLines   m_modemLines;
    bool               m_isModemLinesShown = true;
    ColorFn            m_modemColor;
};
