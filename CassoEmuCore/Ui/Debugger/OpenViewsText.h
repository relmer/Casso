#pragma once

#include "Ui/Debugger/CodeViews.h"
#include "Ui/Debugger/DebuggerViewSnapshot.h"
#include "Ui/Debugger/MemoryWindowViews.h"





////////////////////////////////////////////////////////////////////////////////
//
//  OpenViewsText
//
//  Which optional views are open, as the text the preferences keep, so a
//  restart brings them back: `code2=E000 follow=2 memory3=0300 panel=mmu`.
//  A disassembly view keeps the address at its top, and a memory window its
//  first byte. A view or window in a memory bank has the bank ahead of the
//  address: `code2=BANK2:3000`. The first disassembly view and the first
//  memory window are always open and are written only when they are in a bank.
//
////////////////////////////////////////////////////////////////////////////////

class OpenViewsText
{
public:
    struct OpenViews
    {
        std::array<std::optional<Word>, CodeViews::kMaxCodeViews>              code;
        std::array<std::string, CodeViews::kMaxCodeViews>                      codeSpace;     // empty for the current view
        int                                                                    follow  = 0;
        std::array<std::optional<Word>, MemoryWindowViews::kMaxMemoryWindows>  memory;
        std::array<std::string, MemoryWindowViews::kMaxMemoryWindows>          memorySpace;   // empty for the current view
        std::vector<std::string>                                               panels;
    };

    static std::string  FormatOpenViews (const DebuggerViewSnapshot & snapshot);
    static OpenViews    ParseOpenViews  (const std::string & text);

private:
    static constexpr int  kMaxCodeViews     = CodeViews::kMaxCodeViews;
    static constexpr int  kMaxMemoryWindows = MemoryWindowViews::kMaxMemoryWindows;

    static bool  TryParseAddress (const std::string & value, std::string & outSpace, Word & outAddress);
};
