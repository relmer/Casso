#pragma once

#include "Ui/Debugger/DebuggerViewSnapshot.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CVariableTips
//
//  The tip over a C variable's name in a source line. The variable is looked
//  up in the frame of the function that contains the line: the selected
//  frame when it is one, else the nearest frame of the call stack that is.
//  A name that no frame can read has no tip. Globals have a tip anywhere.
//
////////////////////////////////////////////////////////////////////////////////

class CVariableTips
{
public:
    //  The tip text for `word` on a line of a file, a variable's name or a
    //  member's path such as `p->x`; empty for a word that is no variable.
    static std::string  GetTip (const DebuggerViewSnapshot & snapshot, int fileId, int line, const std::string & word);

    //  The tip for the character `ch` of a source line's text in a list cell,
    //  as GetTip has it for the word there; empty with no C info loaded or
    //  with no word of a variable at the character.
    static std::string  GetCellTip (const DebuggerViewSnapshot & snapshot, int fileId, int line, const std::wstring & cellText, int ch);

    //  The index of the function the line belongs to, by the first address
    //  the line has or the next line with code in its file; -1 for none.
    static int  FindFunctionOfLine (const DebuggerViewSnapshot & snapshot, int fileId, int line);

    //  The frame to read the function's variables in: the selected frame when
    //  it is in the function, else the nearest one.
    static std::optional<size_t>  ChooseFrame (const std::vector<CFrame> & frames, size_t selected, int function);
};
