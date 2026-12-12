#include "Pch.h"
#include "FixtureProvider.h"
#include "HResultAssert.h"
#include "Core/TextEncoding.h"
#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/CDebug/DwarfInfoReader.h"
#include "Debugger/CDebug/ElfImage.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CDebugFixtureTests
//
//  The checked-in C fixtures: the llvm-mos programs and ELF files built by
//  scripts/BuildCFixtures.ps1, and the cc65 program with its debug file. An
//  ELF that contains a path from the machine that built it cannot be
//  reproduced elsewhere, so none may.
//
//  The ELFs are also read through ElfImage and DwarfInfoReader, and the C
//  view checked against bounce.c, calls.c, and area.c.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CDebugFixtureTests)
{
public:

    static constexpr const char * kpszElfFixtures[] =
    {
        "Debugger/LlvmMos/bounce.sys.elf",
        "Debugger/LlvmMos/calls.sys.elf",
    };

    static constexpr const char * kpszOtherFixtures[] =
    {
        "Debugger/LlvmMos/bounce.sys",
        "Debugger/LlvmMos/calls.sys",
        "Debugger/Cc65C/bounce.bin",
        "Debugger/Cc65C/bounce.dbg",
    };

    static constexpr size_t  kElfMagicBytes            = 4;
    static constexpr Byte    kElfMagic[kElfMagicBytes] = { 0x7F, 'E', 'L', 'F' };


    static bool Contains (const std::vector<Byte> & bytes, std::string_view text)
    {
        std::string_view  view ((const char *) bytes.data(), bytes.size());

        return view.find (text) != std::string_view::npos;
    }


    TEST_METHOD (EveryFixtureFileExistsAndHasBytes)
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  bytes;
        size_t             checked = 0;



        for (const char * path : kpszElfFixtures)
        {
            AssertSucceeded (fixtures.OpenFixture (path, bytes), L"an ELF fixture is missing");
            Assert::IsFalse (bytes.empty(), L"an ELF fixture is empty");
            checked++;
        }

        for (const char * path : kpszOtherFixtures)
        {
            AssertSucceeded (fixtures.OpenFixture (path, bytes), L"a fixture is missing");
            Assert::IsFalse (bytes.empty(), L"a fixture is empty");
            checked++;
        }

        Assert::AreEqual (std::size (kpszElfFixtures) + std::size (kpszOtherFixtures), checked);
    }


    TEST_METHOD (EveryLlvmMosElfIsAnElfFile)
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  bytes;



        for (const char * path : kpszElfFixtures)
        {
            AssertSucceeded (fixtures.OpenFixture (path, bytes), L"an ELF fixture is missing");
            Assert::IsTrue (bytes.size() > kElfMagicBytes, L"an ELF fixture is too short");
            Assert::IsTrue (std::equal (std::begin (kElfMagic), std::end (kElfMagic), bytes.begin()),
                            L"an ELF fixture does not start with the ELF magic");
        }
    }


    TEST_METHOD (NoLlvmMosElfContainsAnAbsolutePath)
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  bytes;
        size_t             checked = 0;



        for (const char * path : kpszElfFixtures)
        {
            AssertSucceeded (fixtures.OpenFixture (path, bytes), L"an ELF fixture is missing");

            Assert::IsFalse (Contains (bytes, ":\\"),   L"an ELF fixture has a drive path");
            Assert::IsFalse (Contains (bytes, "Users"), L"an ELF fixture has a user folder");
            checked++;
        }

        Assert::AreEqual (std::size (kpszElfFixtures), checked);
    }


    static void ReadElf (const char * path, ElfImage & elf, CDebugInfo & info)
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  bytes;
        std::string        error;



        AssertSucceeded (fixtures.OpenFixture (path, bytes), L"an ELF fixture is missing");
        AssertSucceeded (ElfImage::Parse (bytes, elf, error), L"the ELF could not be parsed");
        AssertSucceeded (DwarfInfoReader::Read (elf, info, error), L"the DWARF could not be read");
    }

    static int FindFunction (const CDebugInfo & info, std::string_view name)
    {
        for (size_t i = 0; i < info.functions.size(); i++)
        {
            if (info.functions[i].name == name)
            {
                return (int) i;
            }
        }

        return -1;
    }

    //  The type with wrappers of the given kinds removed.
    static int StripType (const CDebugInfo & info, int type, std::initializer_list<CType::Kind> kinds)
    {
        while (type >= 0 && std::ranges::find (kinds, info.types[type].kind) != kinds.end())
        {
            type = info.types[type].target;
        }

        return type;
    }

    static bool HasVariableInChildBlock (const CDebugInfo & info, const CBlock & block, std::string_view name, int depth)
    {
        for (int variable : block.variables)
        {
            if (depth > 0 && info.variables[variable].name == name)
            {
                return true;
            }
        }

        for (int child : block.blocks)
        {
            if (HasVariableInChildBlock (info, info.blocks[child], name, depth + 1))
            {
                return true;
            }
        }

        for (int call : block.inlinedCalls)
        {
            if (info.inlinedCalls[call].block >= 0 && HasVariableInChildBlock (info, info.blocks[info.inlinedCalls[call].block], name, depth))
            {
                return true;
            }
        }

        return false;
    }

    static void CheckRegisters (const CLocationExpression & expression, size_t & checked)
    {
        for (const CLocationPiece & piece : expression.pieces)
        {
            if (piece.kind == CPieceKind::Register || piece.kind == CPieceKind::RegisterOffset)
            {
                Assert::IsTrue (piece.reg.IsMapped(), L"a register operand has no mapping");
                checked++;
            }

            Assert::IsFalse (piece.kind == CPieceKind::NotAvailable, TextEncoding::NarrowToWide (piece.reason).c_str());
        }
    }

    //  Every register operand in every variable and frame base maps.
    static void CheckEveryRegisterMaps (const char * path)
    {
        ElfImage    elf;
        CDebugInfo  info;
        size_t      checked = 0;



        ReadElf (path, elf, info);

        for (const CVariable & variable : info.variables)
        {
            CheckRegisters (variable.location.expression, checked);

            for (const CLocationListEntry & entry : variable.location.list.entries)
            {
                CheckRegisters (entry.expression, checked);
            }
        }

        for (const CFunction & function : info.functions)
        {
            CheckRegisters (function.frameBase, checked);
        }

        Assert::IsTrue (checked > 0, L"no register operand was checked");
    }


    TEST_METHOD (BounceEntryIsAt2003AndRc0IsASymbol)
    {
        ElfImage    elf;
        CDebugInfo  info;



        ReadElf ("Debugger/LlvmMos/bounce.sys.elf", elf, info);

        Assert::AreEqual ((uint32_t) 0x2003, elf.GetEntry());
        Assert::IsNotNull (elf.FindSymbol ("__rc0"));
    }


    TEST_METHOD (BounceBallHasItsMembersAtOffsetsZeroToThree)
    {
        static constexpr const char * kpszMembers[] = { "x", "y", "dx", "dy" };
        ElfImage    elf;
        CDebugInfo  info;
        int         ball = -1;



        ReadElf ("Debugger/LlvmMos/bounce.sys.elf", elf, info);
        ball = info.FindType ("ball", CType::Kind::Struct);

        Assert::IsTrue   (ball >= 0, L"struct ball");
        Assert::AreEqual (std::size (kpszMembers), info.types[ball].members.size());

        for (size_t i = 0; i < std::size (kpszMembers); i++)
        {
            Assert::AreEqual (std::string (kpszMembers[i]), info.types[ball].members[i].name);
            Assert::AreEqual ((uint32_t) i, info.types[ball].members[i].offset);
        }
    }


    TEST_METHOD (BounceRowBaseIsAConstArrayOf24Uint16)
    {
        constexpr uint32_t  kRows   = 24;
        ElfImage            elf;
        CDebugInfo          info;
        int                 rowBase = -1;
        int                 type    = -1;
        int                 element = -1;
        bool                isConst = false;



        ReadElf ("Debugger/LlvmMos/bounce.sys.elf", elf, info);
        rowBase = info.FindGlobal ("rowBase");

        Assert::IsTrue (rowBase >= 0, L"rowBase");
        type    = info.variables[rowBase].type;
        isConst = type >= 0 && info.types[type].kind == CType::Kind::Const;
        type    = StripType (info, type, { CType::Kind::Const });

        Assert::IsTrue   (type >= 0 && info.types[type].kind == CType::Kind::Array, L"an array");
        Assert::AreEqual ((size_t) 1, info.types[type].dimensions.size());
        Assert::AreEqual (kRows,      info.types[type].dimensions[0]);

        element = info.types[type].target;
        isConst = isConst || (element >= 0 && info.types[element].kind == CType::Kind::Const);
        element = StripType (info, element, { CType::Kind::Const });

        Assert::IsTrue   (isConst, L"const");
        Assert::AreEqual (std::string ("uint16_t"), info.types[element].name);
    }


    TEST_METHOD (BounceHasItsGlobalAndTheLoopCounterOfShowCount)
    {
        ElfImage    elf;
        CDebugInfo  info;
        int         showCount = -1;
        bool        found     = false;



        ReadElf ("Debugger/LlvmMos/bounce.sys.elf", elf, info);
        showCount = FindFunction (info, "showCount");

        Assert::IsTrue (info.FindGlobal ("bounces") >= 0, L"bounces");
        Assert::IsTrue (showCount >= 0, L"showCount");

        for (const CInlinedCall & call : info.inlinedCalls)
        {
            if (call.function == showCount && call.block >= 0)
            {
                found = found || HasVariableInChildBlock (info, info.blocks[call.block], "i", 0);
            }
        }

        Assert::IsTrue (found, L"i is in a block inside showCount");
    }


    TEST_METHOD (BounceInlinesEveryFunctionIntoMain)
    {
        static constexpr const char * kpszInlined[] = { "put", "draw", "step", "pause", "showCount" };
        ElfImage    elf;
        CDebugInfo  info;



        ReadElf ("Debugger/LlvmMos/bounce.sys.elf", elf, info);

        Assert::IsTrue (FindFunction (info, "main") >= 0 && !info.functions[FindFunction (info, "main")].ranges.empty(), L"main has code");

        for (const char * name : kpszInlined)
        {
            int  function = FindFunction (info, name);



            Assert::IsTrue (function >= 0, TextEncoding::NarrowToWide (name).c_str());
            Assert::IsTrue (info.functions[function].ranges.empty(), L"an inlined function has no code of its own");
            Assert::IsTrue (std::ranges::any_of (info.inlinedCalls, [&] (const CInlinedCall & call) { return call.function == function; }),
                            TextEncoding::NarrowToWide (name).c_str());
        }
    }


    TEST_METHOD (EveryRegisterOperandMaps)
    {
        CheckEveryRegisterMaps ("Debugger/LlvmMos/bounce.sys.elf");
        CheckEveryRegisterMaps ("Debugger/LlvmMos/calls.sys.elf");
    }


    TEST_METHOD (CallsHasItsFunctionsAndBothCountStatics)
    {
        static constexpr const char * kpszFunctions[] = { "add", "mul", "move", "sumTo", "main", "areaOf", "areaCount" };
        ElfImage    elf;
        CDebugInfo  info;
        int         callsCount = -1;
        int         areaCount  = -1;



        ReadElf ("Debugger/LlvmMos/calls.sys.elf", elf, info);

        for (const char * name : kpszFunctions)
        {
            int  function = FindFunction (info, name);



            Assert::IsTrue (function >= 0 && !info.functions[function].ranges.empty(), TextEncoding::NarrowToWide (name).c_str());
        }

        callsCount = info.FindGlobal ("calls.c", "count");
        areaCount  = info.FindGlobal ("area.c", "count");

        Assert::IsTrue    (callsCount >= 0, L"count in calls.c");
        Assert::IsTrue    (areaCount >= 0,  L"count in area.c");
        Assert::AreNotEqual (callsCount, areaCount);
        Assert::IsTrue    (info.variables[callsCount].scope == CVariableScope::FileStatic);
    }


    TEST_METHOD (CallsHasItsEnumUnionBitFieldsAndFunctionPointer)
    {
        ElfImage    elf;
        CDebugInfo  info;
        int         color   = -1;
        int         word    = -1;
        int         flags   = -1;
        int         op      = -1;



        ReadElf ("Debugger/LlvmMos/calls.sys.elf", elf, info);
        color = info.FindType ("color",    CType::Kind::Enum);
        word  = info.FindType ("word",     CType::Kind::Union);
        flags = info.FindType ("flags",    CType::Kind::Struct);
        op    = info.FindType ("binaryOp", CType::Kind::Typedef);

        Assert::IsTrue   (color >= 0 && word >= 0 && flags >= 0 && op >= 0);
        Assert::AreEqual ((size_t) 3, info.types[color].enumerators.size());
        Assert::AreEqual (std::string ("BLUE"), info.types[color].enumerators[2].name);
        Assert::AreEqual ((size_t) 2, info.types[word].members.size());
        Assert::AreEqual ((size_t) 3, info.types[flags].members.size());
        Assert::AreEqual ((uint32_t) 1, info.types[flags].members[0].bitSize);
        Assert::AreEqual ((uint32_t) 3, info.types[flags].members[1].bitSize);
        Assert::AreEqual ((uint32_t) 4, info.types[flags].members[2].bitSize);
        Assert::AreEqual ((uint32_t) 4, info.types[flags].members[2].bitOffset);

        op = info.types[op].target;
        Assert::IsTrue   (op >= 0 && info.types[op].kind == CType::Kind::Pointer, L"a pointer");
        op = info.types[op].target;
        Assert::IsTrue   (op >= 0 && info.types[op].kind == CType::Kind::Function, L"to a function");
        Assert::AreEqual ((size_t) 2, info.types[op].parameterTypes.size());
    }


    TEST_METHOD (NeitherElfHasSkippedItems)
    {
        size_t  checked = 0;



        for (const char * path : kpszElfFixtures)
        {
            ElfImage    elf;
            CDebugInfo  info;
            std::string items;



            ReadElf (path, elf, info);

            for (const std::string & item : info.skippedItems)
            {
                items += item + "\n";
            }

            Assert::IsFalse (info.units.empty(), L"the ELF has units");
            Assert::IsTrue  (info.skippedItems.empty(), TextEncoding::NarrowToWide (items).c_str());
            checked++;
        }

        Assert::AreEqual (std::size (kpszElfFixtures), checked);
    }
};
