#include "Pch.h"

#include "Debugger/TraceSaveParser.h"

#include "Debugger/AppleWinArgumentForms.h"
#include "Debugger/AppleWinText.h"
#include "Debugger/DebugExpressionEvaluator.h"





static constexpr const char  * s_kpszBlanks = " \t";





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveParser::TraceSaveParser
//
////////////////////////////////////////////////////////////////////////////////

TraceSaveParser::TraceSaveParser (const std::string & text, const IDebugExpressionContext & context, DebugCommand & command) :
    m_context (context),
    m_command (command)
{
    size_t  start = text.find_first_not_of (s_kpszBlanks);
    size_t  end   = text.find_last_not_of  (s_kpszBlanks);



    m_rest = (start == std::string::npos) ? std::string() : text.substr (start, end - start + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveParser::TryParse
//
////////////////////////////////////////////////////////////////////////////////

bool TraceSaveParser::TryParse (std::string & error)
{
    HRESULT  hr        = S_OK;
    bool     isTaken   = false;
    bool     hasColumn = true;



    isTaken = TryTakeFileName (error);
    CBR (isTaken);

    while (!m_rest.empty())
    {
        isTaken = TryTakeOption (error);
        CBR (isTaken);
    }

    if (m_command.cycleColumn == TraceCycleColumn::Off)
    {
        hasColumn = m_command.columns.GetShown() != std::vector<TraceColumn> { TraceColumn::Cycles };
    }

    CBRF (hasColumn, error = "HISTORY SAVE has no columns left with CYCLES OFF.");

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveParser::TryTakeFileName
//
//  One word, or everything between quotation marks.
//
////////////////////////////////////////////////////////////////////////////////

bool TraceSaveParser::TryTakeFileName (std::string & error)
{
    HRESULT  hr        = S_OK;
    size_t   close     = std::string::npos;
    size_t   next      = std::string::npos;
    bool     hasName   = !m_rest.empty();
    bool     isQuoted  = m_rest.starts_with ('"');
    bool     hasClose  = true;
    bool     isEmpty   = false;



    CBRF (hasName, error = "HISTORY SAVE needs a file name.");

    if (!isQuoted)
    {
        m_command.text = TakeWord();
        BAIL_OUT_IF (true, S_OK);
    }

    close    = m_rest.find ('"', 1);
    hasClose = close != std::string::npos;
    CBRF (hasClose, error = "HISTORY SAVE's file name needs a closing quotation mark.");

    isEmpty = close == 1;
    CBRF (!isEmpty, error = "HISTORY SAVE needs a file name.");

    m_command.text = m_rest.substr (0, close + 1);
    next           = m_rest.find_first_not_of (s_kpszBlanks, close + 1);
    m_rest         = (next == std::string::npos) ? std::string() : m_rest.substr (next);

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveParser::TryTakeOption
//
//  A word that isn't an option is an error, since it is most often the rest
//  of a file name without its quotation marks.
//
////////////////////////////////////////////////////////////////////////////////

bool TraceSaveParser::TryTakeOption (std::string & error)
{
    HRESULT      hr      = S_OK;
    std::string  typed   = TakeWord();
    std::string  word    = AppleWinText::ToUpper (typed);
    bool         isTaken = true;
    bool         isSpan  = false;



    if (word == "COLLAPSE")
    {
        m_command.isCollapsed = true;
    }
    else if (word == "CYCLES")
    {
        isTaken = TryTakeCycles (error);
    }
    else if (word == "COLUMNS")
    {
        isTaken = TryTakeColumns (error);
    }
    else if (word == "SKIP")
    {
        isTaken = TryTakeSkip (error);
    }
    else if (word == "CPU")
    {
        isTaken = TryTakeProcessor (error);
    }
    else if (word == "IF")
    {
        isTaken = TryTakeCondition (error);
    }
    else if (word == "LAST")
    {
        isTaken                  = TryChooseEntries (error);
        m_command.isFromLastStop = true;
    }
    else if (word == "MARKS")
    {
        isTaken = TryTakeRange (word, HistoryRange::Marks, error);
    }
    else if (word == "HITS")
    {
        isTaken = TryTakeRange (word, HistoryRange::Hits, error);
    }
    else if (word == "FRAMES")
    {
        isTaken = TryTakeRange (word, HistoryRange::Frames, error);
    }
    else if (word == "COUNT")
    {
        isTaken = TryTakeRange (word, HistoryRange::Count, error);
    }
    else
    {
        isTaken = TryTakeSpan (typed, isSpan, error);
        CBR (isTaken);
        CBRF (isSpan, error = std::format ("HISTORY SAVE has no option \"{}\". A file name with spaces needs quotation marks around it.", typed));
    }

    CBR (isTaken);

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveParser::TryTakeRange
//
//  MARKS has no number, HITS can have a breakpoint's, and FRAMES and COUNT
//  need one above 0.
//
////////////////////////////////////////////////////////////////////////////////

bool TraceSaveParser::TryTakeRange (const std::string & word, HistoryRange range, std::string & error)
{
    HRESULT   hr        = S_OK;
    uint64_t  value     = 0;
    bool      isCounted = range == HistoryRange::Frames || range == HistoryRange::Count;
    bool      isNumber  = range != HistoryRange::Marks && AppleWinArgumentForms::TryParseDecimal (PeekWord(), value, m_context.GetNumberSyntax());
    bool      isFirst   = false;
    bool      isUsable  = !isCounted || (isNumber && value != 0);



    isFirst = TryChooseEntries (error);
    CBR (isFirst);

    CBRF (isUsable, error = std::format ("HISTORY SAVE {} takes a number above 0.", word));

    m_command.historyRange = range;

    if (isNumber)
    {
        m_command.rangeArgument = value;
        (void) TakeWord();
    }

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveParser::TryTakeSpan
//
//  from:to, two cycles in decimal, either one left out for the start or the
//  end of history. outIsSpan is false for any other word.
//
////////////////////////////////////////////////////////////////////////////////

bool TraceSaveParser::TryTakeSpan (const std::string & word, bool & outIsSpan, std::string & error)
{
    HRESULT                  hr        = S_OK;
    NumberSyntax             syntax    = m_context.GetNumberSyntax();
    size_t                   colon     = word.find (':');
    std::optional<uint64_t>  from;
    std::optional<uint64_t>  to;
    uint64_t                 value     = 0;
    bool                     isOrdered = false;
    bool                     isFirst   = false;



    outIsSpan = colon != std::string::npos && word.size() > 1;

    if (outIsSpan && colon > 0)
    {
        outIsSpan = AppleWinArgumentForms::TryParseDecimal (word.substr (0, colon), value, syntax);
        from      = value;
    }

    if (outIsSpan && colon + 1 < word.size())
    {
        outIsSpan = AppleWinArgumentForms::TryParseDecimal (word.substr (colon + 1), value, syntax);
        to        = value;
    }

    BAIL_OUT_IF (!outIsSpan, S_OK);

    isOrdered = !from.has_value() || !to.has_value() || *to > *from;
    CBRF (isOrdered, error = "HISTORY SAVE's span must end after it starts.");

    isFirst = TryChooseEntries (error);
    CBR (isFirst);

    m_command.fromCycle = from;
    m_command.toCycle   = to;

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveParser::TryChooseEntries
//
////////////////////////////////////////////////////////////////////////////////

bool TraceSaveParser::TryChooseEntries (std::string & error)
{
    HRESULT  hr = S_OK;



    CBRF (!m_isChosen, error = "HISTORY SAVE takes only one of LAST, MARKS, HITS, FRAMES, COUNT, and a span in cycles.");
    m_isChosen = true;

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveParser::TryTakeCycles
//
////////////////////////////////////////////////////////////////////////////////

bool TraceSaveParser::TryTakeCycles (std::string & error)
{
    HRESULT      hr     = S_OK;
    std::string  word   = AppleWinText::ToUpper (TakeWord());
    bool         isOff  = word == "OFF";
    bool         isWord = isOff || word == "FROM0";



    CBRF (isWord, error = "HISTORY SAVE CYCLES takes OFF or FROM0.");
    m_command.cycleColumn = isOff ? TraceCycleColumn::Off : TraceCycleColumn::FromFirstLine;

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveParser::TryTakeColumns
//
////////////////////////////////////////////////////////////////////////////////

bool TraceSaveParser::TryTakeColumns (std::string & error)
{
    HRESULT  hr       = S_OK;
    bool     isListed = TraceColumns::TryParseShown (AppleWinText::ToUpper (TakeList()), m_command.columns);



    CBRF (isListed, error = "HISTORY SAVE COLUMNS takes a list with commas, each column once: CYCLES, CPU, PC, BYTES, LABEL, INSTR, REGS, ACCESS, A, X, Y, SP, FLAGS, AF, BC, DE, HL, IX, and IY.");

    m_command.hasColumns = true;

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveParser::TryTakeSkip
//
////////////////////////////////////////////////////////////////////////////////

bool TraceSaveParser::TryTakeSkip (std::string & error)
{
    HRESULT      hr        = S_OK;
    std::string  list      = TakeList();
    bool         isAll     = AppleWinText::ToUpper (list) == "CALLS";
    bool         isRoutine = false;
    size_t       start     = 0;
    size_t       comma     = 0;



    m_command.traceSkip.areCallsSkipped = isAll || m_command.traceSkip.areCallsSkipped;
    BAIL_OUT_IF (isAll, S_OK);

    while (start != std::string::npos)
    {
        TraceSkip::Range  routine;



        comma     = list.find (',', start);
        isRoutine = TryParseRoutine (list.substr (start, (comma == std::string::npos) ? comma : comma - start), routine);
        CBRF (isRoutine, error = "HISTORY SAVE SKIP takes CALLS, or a list of routines with commas, each a name, an address, or a range such as $F800.$FFFF.");

        m_command.traceSkip.routines.push_back (routine);
        start = (comma == std::string::npos) ? comma : comma + 1;
    }

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveParser::TryTakeProcessor
//
////////////////////////////////////////////////////////////////////////////////

bool TraceSaveParser::TryTakeProcessor (std::string & error)
{
    HRESULT         hr        = S_OK;
    DebugProcessor  processor = DebugProcessor::M6502;
    bool            isWord    = DebugProcessorText::TryParse (AppleWinText::ToUpper (TakeWord()), processor);



    CBRF (isWord, error = "HISTORY SAVE CPU takes 6502 or Z80.");
    m_command.traceSkip.processor = processor;

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveParser::TryParseRoutine
//
//  An address, or a range as first.last or first:last. A single address is a
//  range of one.
//
////////////////////////////////////////////////////////////////////////////////

bool TraceSaveParser::TryParseRoutine (const std::string & text, TraceSkip::Range & outRange) const
{
    size_t       mark     = text.find_first_of (".:");
    std::string  problem;
    bool         isParsed = !text.empty() && AppleWinArgumentForms::TryEvaluate (text.substr (0, mark), m_context, outRange.first, problem);



    if (mark == std::string::npos)
    {
        outRange.last = outRange.first;
        return isParsed;
    }

    return isParsed && AppleWinArgumentForms::TryEvaluate (text.substr (mark + 1), m_context, outRange.last, problem) && outRange.first <= outRange.last;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveParser::TryTakeCondition
//
////////////////////////////////////////////////////////////////////////////////

bool TraceSaveParser::TryTakeCondition (std::string & error)
{
    HRESULT      hr           = S_OK;
    std::string  condition    = std::move (m_rest);
    bool         hasCondition = !condition.empty();



    m_rest.clear();

    CBRF (hasCondition, error = "HISTORY SAVE's IF needs a condition after it.");

    hr = DebugExpressionEvaluator::ParseCondition (condition, m_command.expression, error, m_context.GetNumberSyntax());
    CHR (hr);

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveParser::PeekWord
//
////////////////////////////////////////////////////////////////////////////////

std::string TraceSaveParser::PeekWord() const
{
    return m_rest.substr (0, m_rest.find_first_of (s_kpszBlanks));
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveParser::TakeWord
//
//  The first word, taken off the text with the blanks after it.
//
////////////////////////////////////////////////////////////////////////////////

std::string TraceSaveParser::TakeWord()
{
    std::string  word = PeekWord();
    size_t       next = m_rest.find_first_not_of (s_kpszBlanks, word.size());



    m_rest = (next == std::string::npos) ? std::string() : m_rest.substr (next);

    return word;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveParser::TakeList
//
//  A list's words as one, without the blanks beside its commas.
//
////////////////////////////////////////////////////////////////////////////////

std::string TraceSaveParser::TakeList()
{
    std::string  list = TakeWord();



    while (!m_rest.empty() && (list.ends_with (',') || m_rest.starts_with (',')))
    {
        list += TakeWord();
    }

    return list;
}
