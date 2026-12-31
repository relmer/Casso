#pragma once

#include "Pch.h"

#include "Debugger/DebugCommand.h"
#include "Debugger/IDebugExpressionContext.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveParser
//
//  The text after HISTORY SAVE: a file name, in quotation marks when it has
//  spaces, and then the options, in any order:
//
//    COLLAPSE, CYCLES OFF|FROM0, COLUMNS list, SKIP CALLS|list, CPU 6502|Z80
//    LAST, from:to, HITS [breakpoint], FRAMES n, COUNT n, MARKS
//    IF condition, which is the rest of the line
//
//  The second row are the ways to choose the entries, and a command has at
//  most one of them. A list has commas, with or without spaces. The file name
//  in the command includes its quotation marks, as the host's file functions
//  take it.
//
////////////////////////////////////////////////////////////////////////////////

class TraceSaveParser
{
public:
    TraceSaveParser (const std::string & text, const IDebugExpressionContext & context, DebugCommand & command);

    bool  TryParse (std::string & error);

private:
    bool         TryTakeFileName  (std::string & error);
    bool         TryTakeOption    (std::string & error);
    bool         TryTakeRange     (const std::string & word, HistoryRange range, std::string & error);
    bool         TryTakeSpan      (const std::string & word, bool & outIsSpan, std::string & error);
    bool         TryTakeCycles    (std::string & error);
    bool         TryTakeColumns   (std::string & error);
    bool         TryTakeSkip      (std::string & error);
    bool         TryTakeProcessor (std::string & error);
    bool         TryTakeCondition (std::string & error);
    bool         TryChooseEntries (std::string & error);

    bool         TryParseRoutine  (const std::string & text, TraceSkip::Range & outRange) const;
    std::string  PeekWord         () const;
    std::string  TakeWord         ();
    std::string  TakeList         ();

    std::string                      m_rest;      // the text after what was taken, from a word's start
    const IDebugExpressionContext  & m_context;
    DebugCommand                   & m_command;
    bool                             m_isChosen = false;   // a way to choose the entries was taken
};
