#include "Pch.h"

#include "Ui/Debugger/CVariableTips.h"

#include "Core/TextEncoding.h"
#include "Debugger/CDebug/CDebugInfo.h"
#include "Ui/Debugger/SourceLineText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CVariableTips::GetTip
//
////////////////////////////////////////////////////////////////////////////////

std::string CVariableTips::GetTip (const DebuggerViewSnapshot & snapshot, int fileId, int line, const std::string & word)
{
    int                    function = FindFunctionOfLine (snapshot, fileId, line);
    std::optional<size_t>  frame    = (function >= 0) ? ChooseFrame (snapshot.cFrames, snapshot.cFrame, function) : std::nullopt;



    if (frame.has_value() && *frame < snapshot.cFrameTips.size() && snapshot.cFrameTips[*frame].contains (word))
    {
        return snapshot.cFrameTips[*frame].at (word);
    }

    if (snapshot.cTips.contains (word))
    {
        return snapshot.cTips.at (word);
    }

    return std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CVariableTips::GetCellTip
//
//  The same tip as the source pane's, for a source row of a disassembly view,
//  over a member as over a variable.
//
////////////////////////////////////////////////////////////////////////////////

std::string CVariableTips::GetCellTip (const DebuggerViewSnapshot & snapshot, int fileId, int line, const std::wstring & cellText, int ch)
{
    std::string  word;



    if (snapshot.cInfo == nullptr || (snapshot.cTips.empty() && snapshot.cFrames.empty()))
    {
        return std::string();
    }

    word = TextEncoding::WideToNarrow (SourceLineText::GetCExpressionAt (cellText, ch));

    return word.empty() ? std::string() : GetTip (snapshot, fileId, line, word);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CVariableTips::FindFunctionOfLine
//
//  A line with no code of its own, such as a declaration without an
//  initializer, belongs to the function of the next line that has code.
//
////////////////////////////////////////////////////////////////////////////////

int CVariableTips::FindFunctionOfLine (const DebuggerViewSnapshot & snapshot, int fileId, int line)
{
    std::map<std::pair<int, int>, Word>::const_iterator  at;



    if (!snapshot.source.has_value() || snapshot.source->lineAddresses == nullptr || snapshot.cInfo == nullptr)
    {
        return -1;
    }

    at = snapshot.source->lineAddresses->lower_bound ({ fileId, line });

    if (at == snapshot.source->lineAddresses->end() || at->first.first != fileId)
    {
        return -1;
    }

    return snapshot.cInfo->FindFunctionAt (at->second);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CVariableTips::ChooseFrame
//
//  A frame of an inlined call has the inlined function; the function the
//  line belongs to is the one that contains the code, so the frames of the
//  function itself are compared.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<size_t> CVariableTips::ChooseFrame (const std::vector<CFrame> & frames, size_t selected, int function)
{
    std::optional<size_t>  best;
    size_t                 bestDistance = 0;



    for (size_t i = 0; i < frames.size(); i++)
    {
        size_t  distance = (i > selected) ? i - selected : selected - i;

        if (frames[i].function != function)
        {
            continue;
        }

        if (!best.has_value() || distance < bestDistance)
        {
            best         = i;
            bestDistance = distance;
        }
    }

    return best;
}





