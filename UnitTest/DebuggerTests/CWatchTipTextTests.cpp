#include "Pch.h"

#include "Debugger/CWatchRow.h"
#include "Debugger/CWatchTipText.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchTipTextTests
//
//  The source view's tip over a C variable, from its watch rows.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (CWatchTipTextTests)
    {
    public:

        TEST_METHOD (ScalarIsTypeNameAndValue)
        {
            std::vector<CWatchRow>  rows = { { .path = "bounces", .name = "bounces", .typeName = "unsigned int", .value = "7" } };



            Assert::AreEqual (std::string ("unsigned int bounces = 7"), CWatchTipText::Build (rows));
        }



        TEST_METHOD (StructListsItsMembersOneLevelDown)
        {
            std::vector<CWatchRow>  rows =
            {
                { .path = "b",        .name = "b",  .typeName = "struct ball *", .value = "$0FF0", .isExpandable = true },
                { .path = "b->x",     .name = "x",  .typeName = "uint8_t",       .value = "5",     .depth = 1 },
                { .path = "b->y",     .name = "y",  .typeName = "uint8_t",       .value = "optimized out", .isError = true, .depth = 1 },
                { .path = "b->z.q",   .name = "q",  .typeName = "int",           .value = "1",     .depth = 2 },
                { .path = "c",        .name = "c",  .typeName = "struct ball",   .value = "{}" },
                { .path = "c.x",      .name = "x",  .typeName = "uint8_t",       .value = "9",     .depth = 1 },
            };



            Assert::AreEqual (std::string ("struct ball * b = $0FF0\n    x = 5\n    y = optimized out"), CWatchTipText::Build (rows));
        }



        //  A member row that starts the text is labeled by its path, with the
        //  rows under it.
        TEST_METHOD (AMemberIsNamedByItsPath)
        {
            std::vector<CWatchRow>  rows =
            {
                { .path = "b",        .name = "b",  .typeName = "struct ball *", .value = "$0FF0", .isExpandable = true },
                { .path = "b->pos",   .name = "pos", .typeName = "struct point", .value = "{...}", .depth = 1 },
                { .path = "b->pos.x", .name = "x",  .typeName = "uint8_t",       .value = "5",     .depth = 2 },
                { .path = "b->y",     .name = "y",  .typeName = "uint8_t",       .value = "7",     .depth = 1 },
            };



            Assert::AreEqual (std::string ("struct point b->pos = {...}\n    x = 5"), CWatchTipText::Build (std::span<const CWatchRow> (rows).subspan (1)));
        }



        TEST_METHOD (NoRowsIsNoText)
        {
            Assert::AreEqual (std::string(), CWatchTipText::Build ({}));
        }
    };
}
