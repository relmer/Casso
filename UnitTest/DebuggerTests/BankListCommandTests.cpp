#include "Pch.h"

#include "Debugger/Handlers/DataDirectiveHandlers.h"
#include "Debugger/Handlers/SymbolHandlers.h"
#include "Debugger/Handlers/WatchHandlers.h"
#include "HandlerTestRig.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BankListCommandTests
//
//  A bank prefix on a watch, a bookmark, a symbol and a data block stores
//  the address in that bank, and each list prints the bank: `:` in the
//  Casso mode, `/` in the GSSquared and Monitor modes. A watch in a bank
//  reads that bank.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (BankListCommandTests)
    {
    public:

        using WatchRig  = HandlerRig<WatchHandlers>;
        using SymbolRig = HandlerRig<SymbolHandlers>;
        using DataRig   = HandlerRig<DataDirectiveHandlers>;


        //  The spaces a 128K Apple /// lists.
        static void ListApple3Spaces (MockDebugTarget & target)
        {
            target.spaces = { { "BANK0",  0x2000, 0x9FFF }, { "BANK1",  0x2000, 0x9FFF }, { "BANK2", 0x2000, 0x9FFF },
                              { "SYSTEM", 0x0000, 0x1FFF }, { "SYSTEM", 0xA000, 0xFFFF }, { "ROM",   0xF000, 0xFFFF } };
        }

        template <typename Rig>
        static std::string Run (Rig & rig, const std::string & line, CommandMode mode)
        {
            Reply         reply = rig.session.ExecuteLine (line, mode);
            std::string   text;
            std::wstring  where;



            rig.session.FormatReply (reply, mode);

            for (const std::string & part : reply.text)
            {
                text += part + "\n";
            }

            where = TextEncoding::NarrowToWide (line + ": " + text);
            Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status, where.c_str());
            return text;
        }

        static void AssertContains (const std::string & text, const std::string & part)
        {
            std::wstring  where = TextEncoding::NarrowToWide (text);



            Assert::IsTrue (text.find (part) != std::string::npos, where.c_str());
        }



        TEST_METHOD (Casso_WatchListPrintsTheBank)
        {
            WatchRig  rig;



            ListApple3Spaces (rig.target);
            Run (rig, "W bank2:3000", CommandMode::AppleWin);

            Assert::IsTrue (rig.session.GetWatches().GetAll().at (0).space == DebugAddress::MakeBank (2, 0x3000));
            AssertContains (Run (rig, "WL", CommandMode::AppleWin), "#0 BANK2:$3000");
        }


        TEST_METHOD (Casso_WatchInABankReadsThatBank)
        {
            WatchRig  rig;



            ListApple3Spaces (rig.target);
            Run (rig, "W SYSTEM:A000", CommandMode::AppleWin);

            AssertContains (Run (rig, "WL", CommandMode::AppleWin), "#0 SYSTEM:$A000 = $5A5A");
        }


        TEST_METHOD (Casso_BookmarkListPrintsTheBank)
        {
            WatchRig  rig;



            ListApple3Spaces (rig.target);
            Run (rig, "BM BANK1:4000", CommandMode::AppleWin);

            AssertContains (Run (rig, "BML", CommandMode::AppleWin), "BANK1:$4000");
        }


        TEST_METHOD (GSSquared_WatchListPrintsTheBankWithASlash)
        {
            WatchRig     rig;
            std::string  text;



            ListApple3Spaces (rig.target);
            Run (rig, "watch BANK2/3000", CommandMode::GSSquared);

            Run (rig, "watch 00/4000", CommandMode::GSSquared);

            text = Run (rig, "watch", CommandMode::GSSquared);
            AssertContains (text, "[0] BANK2/3000");
            AssertContains (text, "[1] 00/4000");
            Assert::IsTrue (rig.session.GetWatches().GetAll().at (1).space.IsCurrentView());
        }


        TEST_METHOD (Casso_SymbolTakesAndPrintsTheBank)
        {
            SymbolRig     rig;
            DebugAddress  space;



            ListApple3Spaces (rig.target);
            AssertContains (Run (rig, "SYM FOO = BANK2:3000", CommandMode::AppleWin), "BANK2:$3000 FOO");

            Assert::IsTrue (rig.session.GetSymbols().TryGetSpace ("FOO", space));
            Assert::IsTrue (space == DebugAddress::MakeBank (2, 0x3000));
        }


        TEST_METHOD (Casso_DataBlockTakesAndPrintsTheBank)
        {
            DataRig  rig;



            ListApple3Spaces (rig.target);
            AssertContains (Run (rig, "DB TABLE BANK1:5000", CommandMode::AppleWin), "BANK1:$5000-BANK1:$5000");
            AssertContains (Run (rig, "DB", CommandMode::AppleWin),                  "BANK1:$5000");
        }


        TEST_METHOD (Monitor_DataBlockListPrintsTheBankWithASlash)
        {
            DataRig  rig;



            ListApple3Spaces (rig.target);
            Run (rig, "DB TABLE BANK1:5000", CommandMode::AppleWin);

            AssertContains (Run (rig, "/DB", CommandMode::Monitor), "BANK1/$5000");
        }


        TEST_METHOD (CurrentView_PrintsNoBank)
        {
            WatchRig     rig;
            std::string  text;



            Run (rig, "W 3000", CommandMode::AppleWin);
            text = Run (rig, "WL", CommandMode::AppleWin);

            AssertContains (text, "#0 $3000");
            Assert::IsTrue (text.find ("BANK") == std::string::npos, TextEncoding::NarrowToWide (text).c_str());
        }
    };
}
