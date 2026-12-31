#include "Pch.h"

#include "Ui/Debugger/TraceProcessorChoice.h"

#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceProcessorChoice::GetChoice
//
////////////////////////////////////////////////////////////////////////////////

TraceProcessorChoice::Choice TraceProcessorChoice::GetChoice (size_t index)
{
    static constexpr Choice  kChoices[kCount] = { std::nullopt, DebugProcessor::M6502, DebugProcessor::Z80 };



    return index < kCount ? kChoices[index] : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceProcessorChoice::GetIndex
//
////////////////////////////////////////////////////////////////////////////////

size_t TraceProcessorChoice::GetIndex (Choice choice)
{
    return !choice.has_value() ? 0 : *choice == DebugProcessor::M6502 ? 1 : 2;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceProcessorChoice::GetLabels
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> TraceProcessorChoice::GetLabels (const std::string & name6502)
{
    return { L"Both processors", TextEncoding::NarrowToWide (name6502), L"Z80" };
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceProcessorChoice::Format
//
////////////////////////////////////////////////////////////////////////////////

std::string TraceProcessorChoice::Format (Choice choice)
{
    return choice.has_value() ? DebugProcessorText::GetWord (*choice) : "";
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceProcessorChoice::Parse
//
////////////////////////////////////////////////////////////////////////////////

TraceProcessorChoice::Choice TraceProcessorChoice::Parse (const std::string & text)
{
    DebugProcessor  processor = DebugProcessor::M6502;



    return DebugProcessorText::TryParse (text, processor) ? Choice (processor) : std::nullopt;
}
