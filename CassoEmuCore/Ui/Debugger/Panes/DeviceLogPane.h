#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/EventLogPane.h"

class InterruptTimeline;





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogPane
//
//  The DOS, memory, interrupt or device log's rows: the cycle, the
//  address of the access or call, the slot, the device it came from, and what
//  happened, as DeviceEventText has them. A column that a log's entries never
//  have a value for is hidden in it. The bytes a DOS call moved are in a
//  separate row of the log, after the call's; it isn't in the list, and the
//  hex view has its bytes for the call.
//
//  Entries that are one thing are one row: a DOS call and its
//  result, a switch of the memory map a program repeats, an interrupt, and a
//  printed line.
//
////////////////////////////////////////////////////////////////////////////////

class DeviceLogPane : public EventLogPane<IoEvent>
{
public:
    enum Column : size_t
    {
        kTime,
        kCycle,
        kAddress,
        kSlot,
        kSource,
        kPc,
        kInstruction,
        kVector,
        kHandler,
        kLatency,
        kAcknowledged,
        kHandlerTime,
        kRate,
        kMemory,
        kFile,
        kEvent,
        kColumnCount,
    };

    //  The function that returns the symbol at or before an address, or an
    //  empty string.
    using SymbolFn = std::function<std::wstring (Word address)>;

    DeviceLogPane (DxuiListView * list, RequestFn request, IoLogKind kind, SymbolFn symbol = nullptr);

    std::vector<Part>  GetHexParts   (int viewRow) const override;
    Part               GetNewestPart () const override;

    //  The interrupt log's interrupts, or null in another log.
    const InterruptTimeline  * GetInterrupts () const;

    //  The columns as text for the preferences, and back.
    std::string  GetOptionsText () const;
    void         SetOptionsText (const std::string & text);

protected:
    ColumnSpecs                               GetColumnSpecs        () const override;
    bool                                      Matches               (const Row & row, size_t index) const override;
    IEventLogFilter::Kind                     GetFilterKind         (size_t column) const override { return (column == kSlot || column == kSource || column == kMemory || column == kFile) ? IEventLogFilter::Kind::Values : (column == kAddress || column == kLatency || column == kAcknowledged || column == kHandlerTime) ? IEventLogFilter::Kind::Compare : EventLogPane::GetFilterKind (column); }
    void                                      MakeCells             (const Row & row, Cells & out) const override;
    bool                                      HasHexBytes           (const Row & row) const override { return m_kind != IoLogKind::Dos || row.event.kind == IoEventKind::DosData; }
    Bytes                                     FindHexBytes          (size_t index) const override;
    size_t                                    GetLabelColumn        () const override { return (m_kind == IoLogKind::Memory) ? kEvent : kSource; }
    size_t                                    GetTextColumn         () const override { return kEvent; }
    std::optional<std::pair<size_t, size_t>>  GetInstructionColumns () const override { return std::pair<size_t, size_t> (kPc, kInstruction); }
    std::optional<uint64_t>                   GetFilterKey          (const Row & row, size_t column) const override;
    std::optional<uint64_t>                   GetSortNumber         (const Row & row, size_t index, size_t column) const override;

private:
    static std::unique_ptr<Grouper>  MakeGrouper (IoLogKind kind, const SymbolFn & symbol);

    Bytes         GetPrintedBytes   (size_t index) const;

    IoLogKind  m_kind = IoLogKind::Device;
    SymbolFn   m_symbol;

    //  The bytes last returned for a printed line, which are returned again
    //  until the line changes.
    mutable std::pair<uint64_t, size_t>  m_printedKey;
    mutable Bytes                        m_printed;
};
