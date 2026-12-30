#pragma once

#include "Debugger/Pascal/PascalCodeImage.h"
#include "Debugger/Pascal/PascalListingReader.h"
#include "DebuggerTests/Pascal/PascalImageBuilder.h"
#include "TestHelpers.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingRig
//
//  Listings with the compiler's columns, and the code they are of.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalListingRig
{
    //  A declaration line has no level.
    static std::string MakeRow (int number, int segment, int procedure, std::optional<int> level, int offset, const std::string & text)
    {
        return std::format ("{:6}{:4}{:5}:{}{:6} {}\r", number, segment, procedure, level.has_value() ? std::to_string (*level) : std::string ("D"), offset, text);
    }

    //  The listing of the segment PascalSessionRig and PascalRig load: line 5
    //  is procedure 2's statement and line 9 the program's.
    static std::string MakeLoops (int length = 18)
    {
        return MakeRow (1,  1, 1, {}, 1,      "PROGRAM LOOPS;")       +
               MakeRow (2,  1, 1, {}, 3,      "VAR X : INTEGER;")     +
               MakeRow (3,  1, 2, {}, 1,      "PROCEDURE ADD; VAR X : INTEGER;") +
               MakeRow (4,  1, 2, 0,  0,      "BEGIN")                +
               MakeRow (5,  1, 2, 1,  0,      "  X := X + 2;")        +
               MakeRow (6,  1, 2, 0,  5,      "END;")                 +
               MakeRow (7,  1, 2, 0,  length, "")                     +
               MakeRow (8,  1, 1, 0,  0,      "BEGIN")                +
               MakeRow (9,  1, 1, 1,  0,      "  X := X + 2;")        +
               MakeRow (10, 1, 1, 0,  5,      "END.");
    }

    static PascalListing Read (const std::string & text)
    {
        PascalListing  listing;
        std::string    error;
        HRESULT        hr      = PascalListingReader::Read (text, listing, error);



        Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue (SUCCEEDED (hr), TextEncoding::NarrowToWide (error).c_str());
        return listing;
    }

    static PascalCodeImage MakeImage (const BuiltSegment & segment)
    {
        PascalCodeImage  image;
        std::string      error;
        HRESULT          hr    = PascalCodeImage::Read (PascalImageBuilder::MakeCodeFile (std::span (&segment, 1)), image, error);



        Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue (SUCCEEDED (hr), TextEncoding::NarrowToWide (error).c_str());
        return image;
    }

    static BuiltSegment MakeSegment()
    {
        BuiltSegment  segment;



        segment.name       = "LOOPS";
        segment.procedures = { PascalImageBuilder::MakeProcedure (0), PascalImageBuilder::MakeProcedure (1) };
        return segment;
    }
};
