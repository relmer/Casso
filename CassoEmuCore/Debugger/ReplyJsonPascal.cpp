#include "Pch.h"

#include "Debugger/ReplyJson.h"

#include "Core/JsonValue.h"
#include "Debugger/Pascal/PascalReplyText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakePascalPosition
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakePascalPosition (const PascalPosition & position)
{
    return JsonValue (Members { { "segment",   MakeNumber (position.segment) },
                                { "procedure", MakeNumber (position.procedure) },
                                { "offset",    MakeNumber (position.offset) },
                                { "hash",      MakeString (position.segmentHash) } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakePascalFrame
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakePascalFrame (const PascalFrameView & frame)
{
    Members  members;



    members.emplace_back ("position",      MakePascalPosition (frame.position));
    members.emplace_back ("segmentName",   MakeString (frame.segmentName));
    members.emplace_back ("procedureName", MakeString (frame.procedureName));

    if (frame.line > 0)
    {
        members.emplace_back ("file", MakeString (frame.file));
        members.emplace_back ("line", MakeNumber (frame.line));
    }

    return JsonValue (std::move (members));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakePascalReport
//
//  `stop` is true when a Pascal breakpoint, step or error made the stop.
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakePascalReport (const PascalStopReport & report)
{
    Members  members;



    members.emplace_back ("position",      MakePascalPosition (report.position));
    members.emplace_back ("segmentName",   MakeString (report.segmentName));
    members.emplace_back ("procedureName", MakeString (report.procedureName));
    members.emplace_back ("stop",          JsonValue (report.isPascalStop));

    if (report.line > 0)
    {
        members.emplace_back ("file", MakeString (report.file));
        members.emplace_back ("line", MakeNumber (report.line));
    }

    if (!report.variable.empty())
    {
        members.emplace_back ("variable", MakeString (report.variable));
        members.emplace_back ("previous", MakeString (report.previous));
        members.emplace_back ("value",    MakeString (report.value));
    }

    if (report.errorNumber.has_value())
    {
        members.emplace_back ("errorNumber", MakeNumber (*report.errorNumber));
        members.emplace_back ("error",       MakeString (report.error));
    }

    if (!report.assembly.empty())
    {
        members.emplace_back ("assembly", MakeString (report.assembly));
    }

    return JsonValue (std::move (members));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakePascalSpec
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakePascalSpec (const PascalBreakSpec & spec)
{
    static constexpr const char * kKinds[] = { "code", "line", "change", "error" };
    Members                       members;



    members.emplace_back ("kind", MakeString (kKinds[(int) spec.kind]));

    if (spec.hasPosition)
    {
        members.emplace_back ("position", MakePascalPosition (spec.position));
    }

    if (spec.kind == PascalBreakSpec::Kind::Line)
    {
        members.emplace_back ("file", MakeString (spec.file));
        members.emplace_back ("line", MakeNumber (spec.line));
    }

    if (spec.kind == PascalBreakSpec::Kind::Change)
    {
        members.emplace_back ("expression", MakeString (spec.expression));
    }

    if (spec.error.has_value())
    {
        members.emplace_back ("errorNumber", MakeNumber (*spec.error));
    }

    return JsonValue (std::move (members));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplyJson::MakePascal
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ReplyJson::MakePascal (const PascalData & data)
{
    static constexpr const char * kKinds[] = { "pascal", "pascalSegments", "pascalRegisters", "pascalStack", "pascalPCode", "pascalVariables", "pascalDecompiled" };
    static constexpr const char * kUnits[] = { "6502", "pcode", "line" };
    Members                       members;
    std::vector<JsonValue>        rows;



    members.emplace_back ("kind", MakeString (kKinds[(int) data.part]));

    if (data.view == nullptr && !data.IsOfCodeFile())
    {
        return JsonValue (std::move (members));
    }

    switch (data.part)
    {
    case PascalData::Part::Segments:
        for (const PascalSegmentView & segment : data.view->segments)
        {
            DebugAddress  first = PascalAddress::GetDebugAddress (segment.first);
            DebugAddress  last  = PascalAddress::GetDebugAddress (segment.last);
            Members       row   = { { "number", MakeNumber (segment.number) },
                                    { "name",   MakeString (segment.name) },
                                    { "file",   MakeString (segment.file) },
                                    { "first",  MakeNumber (first.GetAddress()) },
                                    { "last",   MakeNumber (last.GetAddress()) },
                                    { "hash",   MakeString (segment.code->hash) } };



            if (!first.IsCurrentView())
            {
                row.emplace_back ("firstBank", MakeNumber (first.GetBank()));
                row.emplace_back ("lastBank",  MakeNumber (last.GetBank()));
            }

            rows.push_back (JsonValue (std::move (row)));
        }

        members.emplace_back ("segments", JsonValue (std::move (rows)));
        break;

    case PascalData::Part::Stack:
        for (const PascalStackWord & word : data.view->stack)
        {
            rows.push_back (JsonValue (Members { { "address", MakeNumber (word.address) }, { "value", MakeNumber (word.value) } }));
        }

        members.emplace_back ("words", JsonValue (std::move (rows)));
        break;

    case PascalData::Part::Variables:
        for (const CWatchRow & row : data.variables)
        {
            rows.push_back (JsonValue (Members { { "path",  MakeString (row.path) },
                                                 { "name",  MakeString (row.name) },
                                                 { "type",  MakeString (row.typeName) },
                                                 { "value", MakeString (row.value) },
                                                 { "depth", MakeNumber (row.depth) },
                                                 { "error", JsonValue (row.isError) } }));
        }

        members.emplace_back ("frame",     MakeNumber ((int) data.frame));
        members.emplace_back ("variables", JsonValue (std::move (rows)));
        break;

    case PascalData::Part::PCode:
        members.emplace_back ("position",    MakePascalPosition (data.position));
        members.emplace_back ("segmentName", MakeString (data.segmentName));

        for (const PCodeLine & line : data.code)
        {
            rows.push_back (JsonValue (Members { { "offset",   MakeNumber ((int) line.offset) },
                                                 { "bytes",    MakeString (PascalReplyText::GetBytes (line)) },
                                                 { "mnemonic", MakeString (line.mnemonic) },
                                                 { "operand",  MakeString (PascalReplyText::GetOperand (line)) } }));
        }

        members.emplace_back ("instructions", JsonValue (std::move (rows)));
        break;

    case PascalData::Part::Decompiled:
        for (const std::string & line : data.lines)
        {
            rows.push_back (MakeString (line));
        }

        members.emplace_back ("file",      MakeString (data.file));
        members.emplace_back ("firstLine", MakeNumber (data.firstLine));
        members.emplace_back ("nextLine",  MakeNumber (data.nextLine));
        members.emplace_back ("lines",     JsonValue (std::move (rows)));
        break;

    default:
        members.emplace_back ("interpreter", MakeString (PascalInterpreterTable::GetText (data.view->interpreter)));
        members.emplace_back ("stepUnit",    MakeString (kUnits[(int) data.stepUnit]));

        for (int i = 0; i < (int) PascalRegister::Count_; i++)
        {
            members.emplace_back (PascalMachine::GetName ((PascalRegister) i), MakeNumber (data.view->registers.Get ((PascalRegister) i)));
        }

        if (!data.view->frames.empty())
        {
            members.emplace_back ("position",      MakePascalPosition (data.view->frames.front().position));
            members.emplace_back ("segmentName",   MakeString (data.view->frames.front().segmentName));
            members.emplace_back ("procedureName", MakeString (data.view->frames.front().procedureName));
            members.emplace_back ("file",          MakeString (data.view->frames.front().file));
            members.emplace_back ("line",          MakeNumber (data.view->frames.front().line));
        }

        break;
    }

    return JsonValue (std::move (members));
}
