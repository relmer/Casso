#pragma once

#include "Debugger/Handlers/MemoryHandlers.h"
#include "Debugger/Handlers/WatchHandlers.h"
#include "Debugger/Pascal/PascalWatchRows.h"
#include "DebuggerTests/Pascal/PascalListingRig.h"
#include "DebuggerTests/Pascal/PascalSessionRig.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalVariableRig
//
//  A session stopped in procedure INNER, which is declared in OUTER and was
//  called by itself: the call stack is INNER, INNER, OUTER, and the program. Every
//  variable has a value, and the listing is loaded.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalVariableRig : HandlerRig<PascalHandlers>
{
    static constexpr const char  * kFile     = "vars.lst";
    static constexpr Word  kCode      = 0x8000;

    //  As on a 256K Apple ///, whose frames and code are in different banks.
    static constexpr Byte  kDataExtension = 0x84;
    static constexpr Byte  kCodeExtension = 0x83;
    static constexpr int   kBanks         = 7;

    static constexpr Word  kInner     = 0x6800;   // the running call's frame
    static constexpr Word  kCaller    = 0x6900;
    static constexpr Word  kOuter     = 0x6A00;
    static constexpr Word  kBase      = 0x6B00;
    static constexpr Word  kNode      = 0x0C00;
    static constexpr Word  kNp        = 0x0D00;
    static constexpr Word  kTitle     = 0x6F00;   // the string OUTER's caller passed
    static constexpr int   kInnerLine = 22;
    static constexpr int   kOuterLine = 26;

    MemoryHandlers      memory;
    WatchHandlers       watches;
    PascalImageBuilder  builder;
    TestCpu             cpu;
    Word                seg = 0;

    //  `offset` is where INNER is, 0 before its copy of TAG and 5 after it.
    //  The interpreters have their memory in one piece, in main and auxiliary
    //  memory, and in the Apple ///'s banks.
    explicit PascalVariableRig (int offset = 5, const PascalInterpreterTable::Row & row = PascalImageBuilder::GetRow (PascalVersion::Apple2_13), bool hasListing = true) :
        builder (target, row.info)
    {
        BuiltFrame  inner  = { .mp = kInner,  .staticLink = kOuter, .dynamicLink = kCaller };
        BuiltFrame  caller = { .mp = kCaller, .staticLink = kOuter, .dynamicLink = kOuter };
        BuiltFrame  outer  = { .mp = kOuter,  .staticLink = kBase,  .dynamicLink = kBase };
        BuiltFrame  main   = { .mp = kBase };



        cpu.InitForTest();
        session.AddHandler (&memory);
        session.AddHandler (&watches);
        if (row.info.IsApple3())
        {
            builder.SetExtensions (kDataExtension, kCodeExtension, kBanks);
        }

        builder.PutInterpreter (row);
        seg = builder.LoadSegment (MakeSegment(), kCode);

        inner.jtab  = builder.GetJtab (seg, 3);
        caller.jtab = builder.GetJtab (seg, 2);
        outer.jtab  = builder.GetJtab (seg, 1);
        inner.seg   = caller.seg = outer.seg = seg;
        inner.ipc   = (Word) (builder.GetEnter (seg, 3) + 6);
        caller.ipc  = (Word) (builder.GetEnter (seg, 2) + 3);
        outer.ipc   = (Word) (builder.GetEnter (seg, 1) + 3);

        inner.words  = { 11, kTitle, 0x4902, 0x004E, 1 };                  // N, TAG's address and its copy, 'IN', and DEPTH'
        caller.words = { 12, kTitle, 0x4F03, 0x5455, 2 };                  // 'OUT'
        outer.words  = { (Word) (kBase + 10 + 2 * 3), 0x0000, 0x3FC0 };    // TOTAL is COUNT, X is 1.5
        main.words   = { 0, 0, 7, 0, 0x0075, 5, kNode, 0, 0x4B03, 0x5941, 0 };

        for (int i = 1; i <= 100; i++)
        {
            main.words.push_back ((Word) (i * 10));
        }

        builder.PutFrame (inner);
        builder.PutFrame (caller);
        builder.PutFrame (outer);
        builder.PutFrame (main);
        builder.PokeData (kNode,          (Word) -5);
        builder.PokeData (kNode + 2,      0);
        builder.PokeData (kTitle,         0x4902);
        builder.PokeData (kTitle + 2,     0x004E);
        builder.Run      (seg, 3, offset, kInner);
        builder.PokeSystem (row.info.base, kBase);
        builder.PokeSystem (row.info.np,   kNp);
        target.registers.sp   = inner.sp;
        target.instructionSet = cpu.GetInstructionSet();

        if (hasListing)
        {
            AssertSucceeded (files.WriteAllText (session.GetHostFiles().ResolvePath (kFile), MakeListing()), L"the listing is not written");
            RunOk (std::string ("PASCAL LISTING ") + kFile);
        }
    }

    static BuiltSegment MakeSegment()
    {
        constexpr Byte  kEnd     = (Byte) PCodeOp::Rnp;
        BuiltSegment    segment;
        BuiltProcedure  main     = PascalImageBuilder::MakeProcedure (0);
        BuiltProcedure  outer    = PascalImageBuilder::MakeProcedure (1);
        BuiltProcedure  inner;



        main.dataBytes       = 222;
        outer.parameterBytes = 2;
        inner.lexLevel       = 2;
        inner.parameterBytes = 4;
        inner.dataBytes      = 6;
        inner.code           = { (Byte) PCodeOp::Lla, 3, (Byte) PCodeOp::Sldl + 1, (Byte) PCodeOp::Sas, 3, (Byte) PCodeOp::Sldl, (Byte) PCodeOp::Stl, 5, kEnd, 0 };
        segment.name         = "VARS";
        segment.procedures   = { main, outer, inner };
        return segment;
    }

    static std::string MakeListing()
    {
        using Rig = PascalListingRig;

        return Rig::MakeRow (1,  1, 1, {}, 1,   "PROGRAM VARS;")                               +
               Rig::MakeRow (2,  1, 1, {}, 3,   "TYPE LINK = ^NODE;")                          +
               Rig::MakeRow (3,  1, 1, {}, 3,   "     NODE = RECORD VALUE : INTEGER; NEXT : LINK END;") +
               Rig::MakeRow (4,  1, 1, {}, 3,   "     COLOR = (RED, GREEN, BLUE);")            +
               Rig::MakeRow (5,  1, 1, {}, 3,   "     WORD3 = STRING[3];")                     +
               Rig::MakeRow (6,  1, 1, {}, 3,   "VAR X, COUNT : INTEGER;")                     +
               Rig::MakeRow (7,  1, 1, {}, 5,   "    FLAGS : PACKED RECORD A, B : 0..7; C : BOOLEAN END;") +
               Rig::MakeRow (8,  1, 1, {}, 6,   "    TINTS : SET OF COLOR;")                   +
               Rig::MakeRow (9,  1, 1, {}, 7,   "    NONE, HEAD : LINK;")                      +
               Rig::MakeRow (10, 1, 1, {}, 9,   "    WHO : STRING[5];")                        +
               Rig::MakeRow (11, 1, 1, {}, 12,  "    LIST : ARRAY[1..100] OF INTEGER;")        +
               Rig::MakeRow (12, 1, 2, {}, 1,   "PROCEDURE OUTER (VAR TOTAL : INTEGER);")      +
               Rig::MakeRow (13, 1, 2, {}, 2,   "VAR X : REAL;")                               +
               Rig::MakeRow (14, 1, 3, {}, 1,   "  PROCEDURE INNER (TAG : WORD3; N : INTEGER);") +
               Rig::MakeRow (15, 1, 3, {}, 5,   "  VAR DEPTH : INTEGER;")                      +
               Rig::MakeRow (20, 1, 3, 0,  0,   "  BEGIN")                                     +
               Rig::MakeRow (22, 1, 3, 1,  5,   "    DEPTH := N;")                             +
               Rig::MakeRow (23, 1, 3, 0,  8,   "  END;")                                      +
               Rig::MakeRow (24, 1, 3, 0,  20,  "")                                            +
               Rig::MakeRow (25, 1, 2, 0,  0,   "BEGIN")                                       +
               Rig::MakeRow (26, 1, 2, 1,  0,   "  TOTAL := TOTAL + 2;")                       +
               Rig::MakeRow (27, 1, 2, 0,  5,   "END;")                                        +
               Rig::MakeRow (28, 1, 2, 0,  18,  "")                                            +
               Rig::MakeRow (29, 1, 1, 0,  0,   "BEGIN")                                       +
               Rig::MakeRow (30, 1, 1, 1,  0,   "  COUNT := COUNT + 2;")                       +
               Rig::MakeRow (31, 1, 1, 0,  5,   "END.");
    }

    Word PeekWord (Word address)
    {
        Word  value = 0;



        Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue (session.GetPascal().GetMachine().GetMemory().TryPeekDataWord (address, value));
        return value;
    }

    //  An interpreter of each layout of memory.
    static std::vector<const PascalInterpreterTable::Row *> GetLayouts()
    {
        return { &PascalImageBuilder::GetRow (PascalVersion::Apple2_13), &PascalImageBuilder::GetRow (PascalVersion::Apple2_13, true), &PascalImageBuilder::GetRow (PascalVersion::Apple3_12) };
    }

    std::string GetText (const Reply & reply)
    {
        std::string  text;



        for (const std::string & line : reply.text)
        {
            text += line + "\n";
        }

        return text;
    }
};
