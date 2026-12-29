#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/LogGrouper.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLogGrouper
//
//  An interrupt's request, the CPU taking it and the end of the request as one
//  row, with the time between them, and how often the device requests one.
//
//  An IRQ the CPU takes is for each request that isn't taken yet, and its row
//  is under the oldest of them.
//
//  UI thread only.
//
////////////////////////////////////////////////////////////////////////////////

class InterruptLogGrouper : public LogGrouper<IoEvent>
{
public:
    using SymbolFn = std::function<std::wstring (Word address)>;

    explicit InterruptLogGrouper (SymbolFn symbol) : m_symbol (std::move (symbol)) {}

    void  AddRowCells   (const Rows & rows, size_t index, Cells & out) const override;
    void  AddGroupCells (const Rows & rows, size_t first, Cells & out) const override;

protected:
    void    Restart   () override;
    void    EndGroups (bool isUnknown) override;
    size_t  FindGroup (const Rows & rows, size_t index) override;

private:
    using DeviceKey = std::tuple<Byte, Byte, Byte>;     // the slot, the device and its number

    struct Request
    {
        uint64_t                 cycle   = 0;
        std::optional<uint64_t>  taken;
        std::optional<uint64_t>  ended;
        std::optional<uint64_t>  since;        // from the device's request before it
        Word                     address = 0;  // where the CPU was
        std::array<Byte, 3>      code    = {}; // and the bytes there
        Word                     handler = 0;  // where it went, or 0 for unknown
        std::string              movement;     // the mouse's, or empty
    };

    static DeviceKey  GetKey (const IoEvent & event) { return { event.slot, event.chip, event.reg }; }

    std::wstring  FormatAddress (Word address) const;
    std::wstring  Format        (const Request & request) const;

    SymbolFn                       m_symbol;
    std::map<size_t, Request>      m_requests;     // by first row
    std::map<DeviceKey, size_t>    m_open;
    std::map<DeviceKey, uint64_t>  m_lastCycles;
};
