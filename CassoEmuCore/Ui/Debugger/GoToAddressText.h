#pragma once

#include "Debugger/DebugProcessor.h"

struct DebuggerViewSnapshot;





////////////////////////////////////////////////////////////////////////////////
//
//  GoToAddressText
//
//  The address typed in a code view's Go to box.
//
////////////////////////////////////////////////////////////////////////////////

class GoToAddressText
{
public:
    static bool                 TryParseGoTo      (const std::wstring & text, const DebuggerViewSnapshot * snapshot, Word & outAddress);
    static std::optional<Word>  FindSymbol        (const std::string & name, const DebuggerViewSnapshot * snapshot, DebugProcessor processor);

    //  The same after an optional memory space on a machine with banks, such
    //  as BANK2:3000. The space is its word, empty for the current view. The
    //  error is for an address the space doesn't have, and empty for text
    //  that isn't an address.
    static bool                 TryParseSpaceGoTo (const std::wstring & text, const DebuggerViewSnapshot * snapshot, std::string & outSpace, Word & outAddress, std::wstring & outError);
};
