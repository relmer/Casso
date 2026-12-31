#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/LogGrouper.h"
#include "Ui/Debugger/Panes/RepeatRuns.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryLogGrouper
//
//  The changes of the memory map a program makes again and again, such as the
//  language card's RAM on for a call and off after it: each change by one
//  instruction is a row with the times it repeats.
//
//  UI thread only.
//
////////////////////////////////////////////////////////////////////////////////

class MemoryLogGrouper : public LogGrouper<IoEvent>
{
public:
    void  AddRowCells   (const Rows & rows, size_t index, Cells & out) const override;
    void  AddGroupCells (const Rows & rows, size_t first, Cells & out) const override;

    //  Where the map with the kMap bits on has reads and writes, as the Memory
    //  column has it: "Main RAM, ROM at $D000".
    static std::wstring  FormatMap (uint16_t bits);

protected:
    void    Restart   () override { m_repeats.Restart(); }
    size_t  FindGroup (const Rows & rows, size_t index) override;

private:
    using ChangeKey = std::tuple<Word, uint32_t, uint16_t, uint16_t, uint16_t>;     // the switch, the instruction, the bits on and off, and the map

    RepeatRuns<ChangeKey>  m_repeats;
};
