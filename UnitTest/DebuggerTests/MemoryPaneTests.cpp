#include "Pch.h"

#include "Ui/Debugger/Panes/MemoryPane.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryPaneTests
//
//  When a memory window asks the CPU thread to read somewhere else. The view
//  scrolls through all 64K, but a snapshot holds only the bytes read for the
//  window; once the rows on screen leave those, the window asks for a read
//  that holds them, with room above and below so a scroll of a row or two does
//  not ask again.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (MemoryPaneTests)
    {
    public:

        static constexpr int  kRows = 8;   // rows on screen, sixteen bytes each



        TEST_METHOD (RowsInsideTheReadAskForNothing)
        {
            Assert::IsFalse (MemoryPane::GetReadStartFor (0x0300, 0x0300, kRows).has_value());
            Assert::IsFalse (MemoryPane::GetReadStartFor (0x0300, (uint64_t) (0x0300 + DebuggerViewState::kMemoryWindowBytes - kRows * 16), kRows).has_value(), L"the last eight rows of the read");
        }


        //  The read start returned is never the read the window has, so rows
        //  past $FFFF, or more rows than fit in one read, request no more.
        TEST_METHOD (TheReadAWindowHasIsNotAskedForAgain)
        {
            static constexpr int  kTallRows = 300;
            Word                  first     = (Word) (0x10000 - DebuggerViewState::kMemoryWindowBytes);
            std::optional<Word>   start;



            Assert::IsFalse (MemoryPane::GetReadStartFor (first, 0xFFFA, kRows).has_value(), L"the vectors at the foot of memory");

            start = MemoryPane::GetReadStartFor (0x1000, 0x1100, kTallRows);
            Assert::IsTrue  (start.has_value(), L"a tall window moved asks once");
            Assert::IsFalse (MemoryPane::GetReadStartFor (*start, 0x1100, kTallRows).has_value(), L"and not again for the read it got");
        }


        TEST_METHOD (ScrollingPastTheEndAsksForAReadAroundTheRows)
        {
            uint64_t             top   = 0x0310 + DebuggerViewState::kMemoryWindowBytes - kRows * 16;
            std::optional<Word>  start = MemoryPane::GetReadStartFor (0x0300, top, kRows);



            Assert::IsTrue   (start.has_value());
            Assert::IsTrue   (*start <= top && *start + DebuggerViewState::kMemoryWindowBytes >= top + kRows * 16,
                              L"the new read holds every row on screen");
            Assert::AreEqual ((Word) 0, (Word) (*start % 16), L"on a row boundary");
            Assert::IsTrue   (*start < top, L"with room to scroll back");
        }


        TEST_METHOD (ScrollingAboveTheStartAsksToo)
        {
            std::optional<Word>  start = MemoryPane::GetReadStartFor (0x0300, 0x02F0, kRows);



            Assert::IsTrue (start.has_value());
            Assert::IsTrue (*start <= 0x02F0);
        }


        TEST_METHOD (TheReadStaysInsideTheAddressSpace)
        {
            Assert::AreEqual ((Word) 0x0000, *MemoryPane::GetReadStartFor (0x0300, 0x0000, kRows));
            Assert::AreEqual ((Word) (0x10000 - DebuggerViewState::kMemoryWindowBytes),
                              *MemoryPane::GetReadStartFor (0x0300, 0xFFF0, kRows), L"the last read ends at $FFFF");
        }


        TEST_METHOD (UndoWaitsWhileTheWindowIsNotEditable)
        {
            DxuiHexView                             view;
            std::vector<std::string>                sent;
            MemoryPane                              pane (1, &view, [] (int, Word) {},
                                                          [&sent] (const DebuggerActionBuilder & build) { sent.push_back (build (CommandMode::AppleWin).echo); },
                                                          [] (const std::string &) {});
            DebuggerViewSnapshot::MemoryWindow      window;
            const Byte                              typed[] = { 0x22 };



            window.first   = 0x0300;
            window.bytes   = std::vector<std::optional<Byte>> (16, std::optional<Byte> (0x11));
            window.regions = std::vector<MemoryRegion> (16, MemoryRegion::MainRam);
            pane.Apply (window);

            view.GetSourceEdit().SetEditable (true);
            Assert::IsTrue   (view.GetSource()->WriteBytes (0x0300, typed));
            Assert::AreEqual ((size_t) 1, sent.size());

            //  A running machine: the window is not editable, and the edit
            //  stays on the undo list for when it is.
            view.GetSourceEdit().SetEditable (false);
            Assert::IsFalse  (pane.Undo(), L"nothing is undone while the window cannot edit");
            Assert::AreEqual ((size_t) 1, sent.size(), L"and no PATCH is sent");

            view.GetSourceEdit().SetEditable (true);
            Assert::IsTrue   (pane.Undo(), L"the edit is still there to undo");
            Assert::AreEqual (std::string ("PATCH 0300 11"), sent.back());
        }


        //  An edit in one bank isn't undone in another, and is there to undo
        //  once the window is back in its bank, or in the next session.
        TEST_METHOD (EachBankHasItsUndo)
        {
            DxuiHexView                         view;
            DxuiHexView                         nextView;
            std::vector<std::string>            sent;
            auto                                run      = [&sent] (const DebuggerActionBuilder & build) { sent.push_back (build (CommandMode::Casso).echo); };
            MemoryPane                          pane (1, &view, [] (int, Word) {}, run, [] (const std::string &) {});
            MemoryPane                          next (1, &nextView, [] (int, Word) {}, run, [] (const std::string &) {});
            DebuggerViewSnapshot::MemoryWindow  window;
            const Byte                          typed[]  = { 0x22 };
            std::string                         saved;



            window.first   = 0x3000;
            window.bytes   = std::vector<std::optional<Byte>> (16, std::optional<Byte> (0x11));
            window.regions = std::vector<MemoryRegion> (16, MemoryRegion::MainRam);
            window.space   = "BANK1";
            pane.Apply (window);

            view.GetSourceEdit().SetEditable (true);
            nextView.GetSourceEdit().SetEditable (true);
            Assert::IsTrue (view.GetSource()->WriteBytes (0x3000, typed));
            Assert::IsTrue (pane.CanUndo());

            window.space = "BANK2";
            pane.Apply (window);
            Assert::IsFalse (pane.CanUndo(), L"no edit was made in bank 2");

            window.space.clear();
            pane.Apply (window);
            Assert::IsFalse  (pane.CanUndo(), L"nor in the current view");
            saved = pane.GetHistoryText();
            Assert::AreEqual (std::string ("|;BANK1=3000:11:22|"), saved);

            window.space    = "BANK1";
            window.bytes[0] = 0x22;
            pane.Apply (window);
            Assert::IsTrue   (pane.Undo(), L"the edit in bank 1");
            Assert::IsTrue   (sent.back().find ("BANK1") != std::string::npos, L"undone in bank 1");

            next.SetHistoryText (saved);
            Assert::IsFalse (next.CanUndo());
            next.Apply (window);
            Assert::IsTrue  (next.CanUndo(), L"the next session has it");

            //  Text an earlier build saved is the current view's.
            next.SetHistoryText ("0300:00:EA|");
            Assert::IsFalse  (next.CanUndo());
            window.space.clear();
            next.Apply (window);
            Assert::IsTrue   (next.CanUndo());
            Assert::AreEqual (std::string ("0300:00:EA|"), next.GetHistoryText());

            next.ClearHistory();
            Assert::AreEqual (std::string ("|"), next.GetHistoryText());
        }


        //  Go to an address partway along a row starts the rows there, and the
        //  addresses stay the 64K's four digits rather than running past
        //  $FFFF into eight, with the usual gap and the outlines' own gutter
        //  between them and the values.
        TEST_METHOD (GoToPartwayAlongARowKeepsFourDigitAddresses)
        {
            constexpr int   kCellW = 8;
            constexpr int   kCellH = 16;
            DxuiHexView     view;
            DxuiDpiScaler   scaler;
            MemoryPane      pane (1, &view, [] (int, Word) {}, [] (const DebuggerActionBuilder &) {}, [] (const std::string &) {});
            RECT            offset = {};
            RECT            value  = {};



            scaler.SetDpi (96);
            pane.Configure (nullptr);
            view.SetCellSizeDip (kCellW, kCellH);
            view.Layout (RECT { 0, 0, 800, 320 }, scaler);

            pane.GoTo (0xBFD1);

            offset = view.GetRowOffsetRect (view.GetTopRow());
            value  = view.GetByteRect (view.GetTopRow() * (uint64_t) view.GetBytesPerRow(), DxuiHexView::Column::Hex);

            Assert::AreEqual ((LONG) (4 * kCellW), offset.right - offset.left, L"$BFD1 labels in four digits");
            Assert::AreEqual ((LONG) ((DxuiHexView::kGutterCells + 1) * kCellW), value.left - offset.right,
                              L"the gap and the outlines' gutter between the address and the values");
        }


        //  The find box searches all of memory: bytes, or text by its low
        //  seven bits, with Match case, Whole word and Regular expression.
        TEST_METHOD (TheFindOptionsApplyToAMemorySearch)
        {
            auto    image  = std::make_shared<DebugMemoryImage>();
            size_t  length = 0;
            auto    put    = [&image] (Word at, const char * text) { for (size_t each = 0; text[each] != 0; each++) { image->bytes[(size_t) at + each] = (Byte) (text[each] | 0x80); } };



            put (0x0400, "HELLO WORLD");
            put (0x2000, "hello");
            put (0x3000, "HELLOS");
            image->bytes[0x0300] = 0xA9;
            image->bytes[0x0301] = 0x42;

            Assert::IsTrue   (MemoryPane::FindHits (*image, L"A9 42", false, false, false, length) == std::vector<Word> { 0x0300 }, L"bytes");
            Assert::AreEqual ((size_t) 2, length);
            Assert::IsTrue   (MemoryPane::FindHits (*image, L"$A9 $42", false, false, false, length) == std::vector<Word> { 0x0300 }, L"bytes with dollar signs");
            Assert::AreEqual ((size_t) 3, MemoryPane::FindHits (*image, L"hello", false, false, false, length).size(), L"text, any case");
            Assert::IsTrue   (MemoryPane::FindHits (*image, L"hello", true,  false, false, length) == std::vector<Word> { 0x2000 }, L"Match case");
            Assert::AreEqual ((size_t) 2, MemoryPane::FindHits (*image, L"HELLO", false, true, false, length).size(), L"Whole word skips HELLOS");
            Assert::IsTrue   (MemoryPane::FindHits (*image, L"W.RLD", true, false, true, length) == std::vector<Word> { 0x0406 }, L"Regular expression");
        }


        //  Next and Previous move through the hits from the caret and wrap at
        //  the ends of memory.
        TEST_METHOD (NextAndPreviousMoveThroughTheHitsAndWrap)
        {
            DxuiHexView     view;
            DxuiDpiScaler   scaler;
            MemoryPane      pane (1, &view, [] (int, Word) {}, [] (const DebuggerActionBuilder &) {}, [] (const std::string &) {});
            auto            image = std::make_shared<DebugMemoryImage>();
            int             index = 0;
            int             count = 0;



            image->bytes[0x1000] = 0xEA;
            image->bytes[0x2000] = 0xEA;

            scaler.SetDpi (96);
            pane.Configure (nullptr);
            view.SetCellSizeDip (8, 16);
            view.Layout (RECT { 0, 0, 800, 320 }, scaler);
            pane.SetMemoryImage (image);
            pane.GoTo (0x0000);

            Assert::IsTrue   (pane.SelectMatch (L"EA", false, false, false, true, index, count) == DxuiFindResult::Found);
            Assert::AreEqual (2, count);
            Assert::AreEqual (1, index, L"the first hit after the caret");
            Assert::IsTrue   (pane.SelectMatch (L"EA", false, false, false, true, index, count) == DxuiFindResult::Found);
            Assert::AreEqual (2, index);
            Assert::IsTrue   (pane.SelectMatch (L"EA", false, false, false, true, index, count) == DxuiFindResult::Wrapped, L"past the last hit, round to the first");
            Assert::AreEqual (1, index);
            Assert::IsTrue   (pane.SelectMatch (L"EA", false, false, false, false, index, count) == DxuiFindResult::Wrapped, L"before the first, round to the last");
            Assert::AreEqual (2, index);
            Assert::AreEqual (1, pane.GetFindCurrent(), L"the current hit is drawn in the current-match color");
        }
    };
}
