#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/LogGrouper.h"
#include "Ui/Debugger/Panes/ToggleRuns.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogGrouper
//
//  The device log's entries that are one thing: the bytes of a printed line,
//  the tones of the cassette's output and input, and a mouse's moves one way.
//
//  UI thread only.
//
////////////////////////////////////////////////////////////////////////////////

class DeviceLogGrouper : public LogGrouper<IoEvent>
{
public:
    void  AddGroupCells (const Rows & rows, size_t first, Cells & out) const override;

    //  The bytes sent to the printer in a group.
    std::vector<Byte>  GetPrinted (const Rows & rows, size_t first) const;

protected:
    void    Restart   () override;
    void    EndGroups (bool isUnknown) override;
    size_t  FindGroup (const Rows & rows, size_t index) override;

private:
    static constexpr size_t    kMaxLine   = 256;
    static constexpr uint64_t  kMaxPause  = 2'040'968;   // two seconds
    static constexpr Byte      kCharacter = 0x7F;
    static constexpr Byte      kReturn    = 0x0D;
    static constexpr Byte      kLineFeed  = 0x0A;

    static std::wstring  FormatPrinted (std::span<const Byte> bytes);

    size_t  FindLine (const Rows & rows, size_t index);

    ToggleRuns             m_tapeOut;
    ToggleRuns             m_tapeIn;
    std::optional<size_t>  m_line;
    size_t                 m_lineCount = 0;
    uint64_t               m_lineCycle = 0;
    Byte                   m_lineLast  = 0;
    std::optional<size_t>  m_move;
    Byte                   m_moveWay   = 0;
};
