#include "Pch.h"

#include "Debugger/Pascal/PCodeDialect.h"
#include "Debugger/Pascal/PascalReplyText.h"

#include "Debugger/Reply.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalReplyText::GetPlace
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalReplyText::GetPlace (const PascalStopReport & report)
{
    if (report.line > 0)
    {
        return std::format ("{} line {}, {}", report.file, report.line, report.procedureName);
    }

    return std::format ("{}{}, {}, offset {}",
                        report.segmentName.starts_with ("segment ") ? "" : "segment ",
                        report.segmentName,
                        report.procedureName,
                        report.position.offset);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalReplyText::GetErrorText
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalReplyText::GetErrorText (int number)
{
    const char  * text = PCodeDialect::Get (PCodeDialectId::Apple2).GetErrorText (number);



    return (text != nullptr) ? text : "Unknown error";
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalReplyText::DescribeResult
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalReplyText::DescribeResult (const PascalStopReport & report)
{
    const char  * at = (report.line > 0) ? "at " : "in ";



    if (report.errorNumber.has_value())
    {
        return std::format ("execution error {}: {} {}{}", *report.errorNumber, report.error, at, GetPlace (report));
    }

    if (!report.variable.empty())
    {
        return std::format ("{} changed from {} to {}, stopped {}{}", report.variable, report.previous, report.value, at, GetPlace (report));
    }

    if (!report.assembly.empty())
    {
        return std::format ("stopped at the start of {}, a 6502 procedure called {}{}", report.assembly, at, GetPlace (report));
    }

    return std::format ("stopped {}{}", at, GetPlace (report));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalReplyText::DescribeStop
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalReplyText::DescribeStop (const StopEvent & stop)
{
    std::string  text = DescribeResult (*stop.pascalReport);



    if (stop.breakpointId.has_value())
    {
        return std::format ("Breakpoint #{}: {}", *stop.breakpointId, text);
    }

    text[0] = (char) toupper ((unsigned char) text[0]);
    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalReplyText::DescribeTarget
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalReplyText::DescribeTarget (const BreakpointInfo & breakpoint)
{
    if (!breakpoint.pascalSpec.has_value())
    {
        return "Pascal";
    }

    const PascalBreakSpec & spec = *breakpoint.pascalSpec;



    switch (spec.kind)
    {
    case PascalBreakSpec::Kind::Line:   return "Pascal " + spec.GetPlace();
    case PascalBreakSpec::Kind::Change: return "Pascal " + spec.expression + " changing";
    case PascalBreakSpec::Kind::Error:  return spec.error.has_value() ? std::format ("Pascal execution error {}", *spec.error) : std::string ("any Pascal execution error");
    default:                            return "Pascal p-code " + spec.GetPlace();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalReplyText::GetStepUnitText
//
////////////////////////////////////////////////////////////////////////////////

const char * PascalReplyText::GetStepUnitText (StepUnit unit)
{
    return (unit == StepUnit::PCode)      ? "p-code instruction"
         : (unit == StepUnit::SourceLine) ? "source line"
         :                                  "6502 instruction";
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalReplyText::GetBytes
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalReplyText::GetBytes (const PCodeLine & line)
{
    std::string  text;



    for (Byte value : line.bytes)
    {
        text += std::format ("{}{:02X}", text.empty() ? "" : " ", value);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalReplyText::GetOperand
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalReplyText::GetOperand (const PCodeLine & line)
{
    return line.target.has_value() ? std::to_string ((int) *line.target) : line.operand;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalReplyText::Format
//
//  Only the parts other than p-code are read from the view.
//
////////////////////////////////////////////////////////////////////////////////

void PascalReplyText::Format (const PascalData & data, Lines & outLines)
{
    if (data.view == nullptr && !data.IsOfCodeFile())
    {
        return;
    }

    switch (data.part)
    {
    case PascalData::Part::Segments:  FormatSegments  (data, outLines); break;
    case PascalData::Part::Registers: FormatRegisters (data, outLines); break;
    case PascalData::Part::Stack:     FormatStack     (data, outLines); break;
    case PascalData::Part::PCode:     FormatPCode     (data, outLines); break;
    case PascalData::Part::Variables: FormatVariables (data, outLines); break;
    case PascalData::Part::Decompiled: FormatDecompiled (data, outLines); break;
    default:                          FormatSummary   (data, outLines); break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalReplyText::FormatSummary
//
////////////////////////////////////////////////////////////////////////////////

void PascalReplyText::FormatSummary (const PascalData & data, Lines & outLines)
{
    outLines.push_back (PascalInterpreterTable::GetText (data.view->interpreter));

    if (!data.view->frames.empty())
    {
        const PascalFrameView & frame = data.view->frames.front();



        outLines.push_back (std::format ("Segment {} ({}), {}, offset {}{}", frame.position.segment, frame.segmentName, frame.procedureName, frame.position.offset,
                                         frame.line > 0 ? std::format (", {} line {}", frame.file, frame.line) : std::string()));
    }

    outLines.push_back (std::format ("Steps go by {}.", GetStepUnitText (data.stepUnit)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalReplyText::FormatSegments
//
////////////////////////////////////////////////////////////////////////////////

void PascalReplyText::FormatSegments (const PascalData & data, Lines & outLines)
{
    if (data.view->segments.empty())
    {
        outLines.push_back ("No segment is loaded.");
    }

    for (const PascalSegmentView & segment : data.view->segments)
    {
        outLines.push_back (std::format ("{:2}  {:<11}  {}-${:04X}  {}", segment.number, segment.name, PascalAddress::Format (segment.first), PascalAddress::GetDebugAddress (segment.last + 1).GetAddress(),
                                         segment.file.empty() ? std::string ("not on a mounted disk") : segment.file));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalReplyText::FormatRegisters
//
////////////////////////////////////////////////////////////////////////////////

void PascalReplyText::FormatRegisters (const PascalData & data, Lines & outLines)
{
    std::string  text;



    for (int i = 0; i < (int) PascalRegister::Count_; i++)
    {
        text += std::format ("{}{}={:04X}", text.empty() ? "" : "  ", PascalMachine::GetName ((PascalRegister) i), data.view->registers.Get ((PascalRegister) i));
    }

    outLines.push_back (text);

    if (!data.view->frames.empty())
    {
        const PascalFrameView & frame = data.view->frames.front();



        outLines.push_back (std::format ("Segment {} ({}), {}, offset {}", frame.position.segment, frame.segmentName, frame.procedureName, frame.position.offset));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalReplyText::FormatStack
//
////////////////////////////////////////////////////////////////////////////////

void PascalReplyText::FormatStack (const PascalData & data, Lines & outLines)
{
    if (data.view->stack.empty())
    {
        outLines.push_back ("The evaluation stack is empty.");
    }

    for (size_t i = 0; i < data.view->stack.size(); i++)
    {
        const PascalStackWord & word = data.view->stack[i];



        outLines.push_back (std::format ("{:3}  ${:04X}  {:04X}  {}", i, word.address, word.value, (int16_t) word.value));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalReplyText::FormatPCode
//
//  `>` is at the instruction the p-machine is at.
//
////////////////////////////////////////////////////////////////////////////////

void PascalReplyText::FormatPCode (const PascalData & data, Lines & outLines)
{
    const PascalFrameView  * frame  = (data.view != nullptr && !data.view->frames.empty()) ? &data.view->frames.front() : nullptr;
    bool                     isHere = frame != nullptr && frame->position.segment == data.position.segment && frame->position.procedure == data.position.procedure &&
                                      frame->position.segmentHash == data.position.segmentHash;



    outLines.push_back (std::format ("Segment {} ({}), procedure {}", data.position.segment, data.segmentName, data.position.procedure));

    for (const PCodeLine & line : data.code)
    {
        bool  isNext = isHere && (int) line.offset == frame->position.offset;



        outLines.push_back (std::format ("{}{:5}  {:<12} {:<5} {}", isNext ? ">" : " ", line.offset, GetBytes (line), line.mnemonic, GetOperand (line)));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalReplyText::FormatDecompiled
//
//  Each line by its number in the file, which a breakpoint takes. `>` is at the line
//  the program is at.
//
////////////////////////////////////////////////////////////////////////////////

void PascalReplyText::FormatDecompiled (const PascalData & data, Lines & outLines)
{
    int  number = data.firstLine;



    outLines.push_back (data.file);

    for (const std::string & line : data.lines)
    {
        outLines.push_back (std::format ("{}{:5}  {}", (number == data.nextLine) ? ">" : " ", number, line));
        number++;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalReplyText::FormatFrames
//
//  The active procedures, innermost first, with the line each is at, or its
//  offset with no line.
//
////////////////////////////////////////////////////////////////////////////////

void PascalReplyText::FormatFrames (const PascalView * view, Lines & outLines)
{
    if (view == nullptr)
    {
        return;
    }

    for (const PascalFrameView & frame : view->frames)
    {
        outLines.push_back (std::format ("{:<14}  {} in {}{}", PascalBreakSpec::FormatPosition (frame.position), frame.procedureName, frame.segmentName,
                                         frame.line > 0 ? std::format (", {} line {}", frame.file, frame.line) : std::string()));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalReplyText::FormatVariables
//
////////////////////////////////////////////////////////////////////////////////

void PascalReplyText::FormatVariables (const PascalData & data, Lines & outLines)
{
    constexpr int            kIndent = 2;
    const PascalFrameView  * frame   = (data.frame < data.view->frames.size()) ? &data.view->frames[data.frame] : nullptr;



    if (frame == nullptr)
    {
        return;
    }

    outLines.push_back (std::format ("Variables of {}", frame->procedureName));

    for (const CWatchRow & row : data.variables)
    {
        outLines.push_back (std::format ("{}{}{} = {}", std::string ((size_t) (row.depth + 1) * kIndent, ' '), row.name,
                                         row.typeName.empty() ? std::string() : " : " + row.typeName, row.value));
    }

    for (size_t i = 0; i < frame->words.size() && data.variables.empty(); i++)
    {
        outLines.push_back (std::format ("{}word {} = {} (${:04X})", std::string (kIndent, ' '), frame->words[i].number, (int16_t) frame->words[i].value, frame->words[i].value));
    }
}
