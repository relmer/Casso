#include "Pch.h"

#include "Debugger/BreakpointTable.h"
#include "Debugger/DataBlockTable.h"
#include "Debugger/SymbolTable.h"
#include "Debugger/WatchTable.h"
#include "Debugger/WatchpointTable.h"
#include "MockDebugTarget.h"
#include "MockExpressionContext.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BankBreakpointTests
//
//  Breakpoints, data breakpoints and watches in one Apple /// bank stop only
//  on an access that resolves to that bank; an entry in the current view
//  stops in every bank.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (BankBreakpointTests)
    {
    public:

        static constexpr Byte  kNop   = 0xEA;
        static constexpr Byte  kValue = 0x42;
        static constexpr int   kRuns  = 1000;


        //  A target whose switched region resolves to the bank set in bank.
        class BankedTarget : public MockDebugTarget
        {
        public:
            Byte  bank = 0;

            DebugAddress ResolveCurrentView (Word address) const override
            {
                bool  isBanked = address >= DebugAddress::kFirstBanked && address <= DebugAddress::kLastBanked;



                return isBanked ? DebugAddress::MakeBank (bank, address) : DebugAddress::MakeSystem (address);
            }
        };



        TEST_METHOD (Breakpoint_InABank_StopsOnlyInThatBank)
        {
            int                    nextId = 0;
            BreakpointTable        table (nextId);
            BankedTarget           target;
            MockExpressionContext  context;
            int                    hitId  = -1;



            table.SetTarget  (&target);
            table.AddAddress (DebugAddress::MakeBank (2, 0x3000), 0x3000);

            target.bank = 1;
            Assert::IsFalse (table.TryMatchBeforeInstruction (0x3000, kNop, context, hitId), L"bank 1");

            target.bank = 2;
            Assert::IsTrue  (table.TryMatchBeforeInstruction (0x3000, kNop, context, hitId), L"bank 2");
        }


        TEST_METHOD (Breakpoint_InTheCurrentView_StopsInEveryBank)
        {
            int                    nextId = 0;
            BreakpointTable        table (nextId);
            BankedTarget           target;
            MockExpressionContext  context;
            int                    hitId  = -1;



            table.SetTarget  (&target);
            table.AddAddress ((Word) 0x3000, 0x3000);

            for (Byte bank : { (Byte) 0, (Byte) 1, (Byte) 2 })
            {
                target.bank = bank;
                Assert::IsTrue (table.TryMatchBeforeInstruction (0x3000, kNop, context, hitId));
            }
        }


        TEST_METHOD (Breakpoint_AlternatingBanks_StopsOnlyInItsBank)
        {
            int                    nextId = 0;
            BreakpointTable        table (nextId);
            BankedTarget           target;
            MockExpressionContext  context;
            int                    hitId  = -1;
            int                    stops  = 0;
            Breakpoint             entry;



            table.SetTarget  (&target);
            table.AddAddress (DebugAddress::MakeBank (2, 0x3000), 0x3000);

            for (int run = 0; run < kRuns; run++)
            {
                target.bank = (run % 2 == 0) ? (Byte) 1 : (Byte) 2;

                if (table.TryMatchBeforeInstruction (0x3000, kNop, context, hitId))
                {
                    Assert::AreEqual ((Byte) 2, target.bank, L"a stop in bank 1");
                    stops++;
                }
            }

            Assert::AreEqual (kRuns / 2, stops);
            Assert::IsTrue   (table.TryFind (hitId, entry));
            Assert::AreEqual ((uint32_t) (kRuns / 2), entry.hits, L"a hit counted in bank 1");
        }


        TEST_METHOD (ValueBreakpoint_InABank_StopsOnlyInThatBank)
        {
            int                     nextId = 0;
            BreakpointTable         table (nextId);
            BankedTarget            target;
            MockExpressionContext   context;
            int                     hitId  = -1;
            std::optional<int32_t>  conditionValue;



            table.SetTarget      (&target);
            table.AddMemoryValue (DebugAddress::MakeBank (3, 0x4000), 0x4000, kValue);

            target.bank = 2;
            Assert::IsFalse (table.TryMatchWrite (0x4000, kValue, context, hitId, conditionValue));

            target.bank = 3;
            Assert::IsTrue  (table.TryMatchWrite (0x4000, kValue, context, hitId, conditionValue));
        }


        TEST_METHOD (Watchpoint_InABank_StopsOnlyInThatBank)
        {
            int              nextId = 0;
            WatchpointTable  table (nextId);
            BankedTarget     target;



            table.SetTarget (&target);
            table.Add       (WatchAccess::Write, DebugAddress::MakeBank (2, 0x5000), 0x5000);

            target.bank = 1;
            table.OnWatchedAccess (0x5000, kValue, BusAccess::Write, std::nullopt);
            Assert::IsFalse (table.HasPendingStop(), L"bank 1");

            target.bank = 2;
            table.OnWatchedAccess (0x5000, kValue, BusAccess::Write, std::nullopt);
            Assert::IsTrue  (table.HasPendingStop(), L"bank 2");

            table.SetTarget (nullptr);
        }


        TEST_METHOD (Watchpoint_InTheCurrentView_StopsInEveryBank)
        {
            int              nextId = 0;
            WatchpointTable  table (nextId);
            BankedTarget     target;



            table.SetTarget (&target);
            table.Add       (WatchAccess::Write, (Word) 0x5000, 0x5000);

            target.bank = 1;
            table.OnWatchedAccess (0x5000, kValue, BusAccess::Write, std::nullopt);
            Assert::IsTrue (table.HasPendingStop());

            table.SetTarget (nullptr);
        }


        TEST_METHOD (DataBlock_InABank_IsDataOnlyInThatBank)
        {
            DataBlockTable  blocks;
            BankedTarget    target;
            DataBlockEntry  entry;



            blocks.SetViewResolver ([&target] (Word address) { return target.ResolveCurrentView (address); });
            blocks.Add ("ONE", DebugAddress::MakeBank (1, 0x3000), 0x300F, DataBlockKind::Bytes, 8);
            blocks.Add ("TWO", DebugAddress::MakeBank (2, 0x3000), 0x3007, DataBlockKind::Text,  8);

            Assert::AreEqual ((size_t) 2, blocks.GetAll().size(), L"the same addresses in two banks");

            target.bank = 1;
            Assert::IsTrue   (blocks.TryFindAt (0x3000, entry));
            Assert::AreEqual (std::string ("ONE"), entry.name);

            target.bank = 2;
            Assert::IsTrue   (blocks.TryFindAt (0x3000, entry));
            Assert::AreEqual (std::string ("TWO"), entry.name);
            Assert::IsFalse  (blocks.TryFindAt (0x3008, entry), L"bank 1's block is longer");

            target.bank = 0;
            Assert::IsFalse  (blocks.TryFindAt (0x3000, entry));

            blocks.Remove    ((Word) 0x3000, 0x300F);
            Assert::AreEqual ((size_t) 2, blocks.GetAll().size(), L"neither bank is mapped");

            blocks.Remove    (DebugAddress::MakeBank (1, 0x3000), 0x300F);
            Assert::AreEqual ((size_t) 1, blocks.GetAll().size());
            Assert::AreEqual (std::string ("TWO"), blocks.GetAll().front().name);
        }


        TEST_METHOD (Tables_KeepTheSpace)
        {
            WatchTable      watches;
            DataBlockTable  blocks;
            SymbolTable     symbols;
            WatchItem       item;
            DebugAddress    space;



            watches.Add (DebugAddress::MakeBank (2, 0x3000));
            Assert::IsTrue   (watches.TryFind (0, item));
            Assert::AreEqual ((Word) 0x3000, item.address);
            Assert::IsTrue   (item.space == DebugAddress::MakeBank (2, 0x3000));

            watches.AddAt (5, (Word) 0x0800);
            Assert::IsTrue   (watches.TryFind (5, item));
            Assert::IsTrue   (item.space.IsCurrentView(), L"an address without a bank");

            blocks.Add ("", DebugAddress::MakeSystem (0xA000), 0xA00F, DataBlockKind::Bytes, 8);
            Assert::IsTrue   (blocks.GetAll().at (0).space == DebugAddress::MakeSystem (0xA000));
            Assert::AreEqual ((Word) 0xA000, blocks.GetAll().at (0).first);

            symbols.SetEnabled  (SymbolTableId::User, true);
            symbols.Add         (SymbolTableId::User, "BUFFER", DebugAddress::MakeBank (1, 0x6000));
            Assert::IsTrue      (symbols.TryGetSpace ("buffer", space));
            Assert::IsTrue      (space == DebugAddress::MakeBank (1, 0x6000));
        }
    };
}
