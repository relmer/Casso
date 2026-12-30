#pragma once

#include "Debugger/Pascal/PascalCodeImage.h"
#include "Debugger/Pascal/PascalDecompiledText.h"
#include "Debugger/Pascal/PascalDecompiler.h"
#include "DebuggerTests/Pascal/PascalListingRig.h"
#include "DebuggerTests/Pascal/PCodeText.h"
#include "PCodeDisassembler.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDecompileRig
//
//  Pascal made from procedures as p-code text.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalDecompileRig
{
    using Assert = Microsoft::VisualStudio::CppUnitTestFramework::Assert;

    static PascalDecompiledText Decompile (std::vector<BuiltProcedure> procedures, const std::string & name = "TEST", std::span<const UserLabel> labels = {})
    {
        BuiltSegment          segment;
        PascalDecompiledText  text;



        segment.name       = name;
        segment.procedures = std::move (procedures);
        PascalDecompiler::Decompile (PascalListingRig::MakeImage (segment), nullptr, text, labels);

        return text;
    }

    static std::string Join (const PascalDecompiledText & text, int first = 1, int last = INT_MAX)
    {
        std::string  joined;



        for (int line = first; line <= last && line <= (int) text.lines.size(); line++)
        {
            joined += text.lines[(size_t) line - 1] + "\n";
        }

        return joined;
    }

    //  The statements of a program with one procedure, without the BEGIN and END.
    static std::string GetBody (const std::string & code)
    {
        PascalDecompiledText  text  = Decompile ({ PCodeText::Make (code + "; RBP 0", 0, 2) });
        int                   begin = 0;



        for (size_t i = 0; i < text.lines.size(); i++)
        {
            begin = (text.lines[i] == "BEGIN") ? (int) i + 1 : begin;
        }

        Assert::IsTrue (begin > 0, TextEncoding::NarrowToWide (Join (text)).c_str());
        return Join (text, begin + 1, (int) text.lines.size() - 2);
    }

    static void CheckBody (const std::string & code, const std::string & expected)
    {
        Assert::AreEqual (expected, GetBody (code), TextEncoding::NarrowToWide (code).c_str());
    }

    static void CheckHas (const PascalDecompiledText & text, const std::string & part)
    {
        Assert::IsTrue (Join (text).contains (part), TextEncoding::NarrowToWide (part + "\nisn't in\n" + Join (text)).c_str());
    }

    //  The last one, since the bytes after it aren't code.
    static const PCodeLine * FindReturn (const std::vector<PCodeLine> & lines)
    {
        const PCodeLine  * last = nullptr;



        for (const PCodeLine & line : lines)
        {
            last = PCodeDisassembler::IsReturn (line) ? &line : last;
        }

        return last;
    }

    static std::vector<PCodeLine> GetLines (const BuiltProcedure & procedure)
    {
        BuiltSegment            segment;
        std::vector<PCodeLine>  lines;



        segment.name       = "TEST";
        segment.procedures = { procedure };
        PascalListingRig::MakeImage (segment).FindSegment (1)->GetInstructions (1, lines);

        return lines;
    }
};
