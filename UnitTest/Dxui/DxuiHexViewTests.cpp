#include "Pch.h"

#include "MockDxuiPainter.h"
#include "MockDxuiTextRenderer.h"
#include "MockDxuiTheme.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CountingHexSource
//
//  A run of bytes whose values are their own offsets, counting every byte the
//  view reads so a test can verify it reads only the rows it draws.
//
////////////////////////////////////////////////////////////////////////////////

class CountingHexSource : public IDxuiHexSource
{
public:
    explicit CountingHexSource (uint64_t count) : m_count (count) {}

    uint64_t  GetByteCount() const override { return m_count; }

    void  ReadBytes (uint64_t offset, std::span<uint8_t> out) const override
    {
        for (size_t idx = 0; idx < out.size(); idx++)
        {
            out[idx] = (uint8_t) ((offset + idx) & 0xFF);
        }

        m_bytesRead += out.size();
    }

    uint64_t  GetBytesRead() const { return m_bytesRead; }

private:
    uint64_t          m_count     = 0;
    mutable uint64_t  m_bytesRead = 0;
};





class MarkedHexSource : public CountingHexSource
{
public:
    explicit MarkedHexSource (uint64_t count) : CountingHexSource (count) {}

    //  Bytes 3 and 7 have mark 1.
    void  ReadMarks (uint64_t offset, std::span<uint8_t> out) const override
    {
        for (size_t idx = 0; idx < out.size(); idx++)
        {
            out[idx] = (offset + idx == 3 || offset + idx == 7) ? uint8_t (1) : uint8_t (0);
        }
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  VectorHexSource
//
//  Bytes given as a string, for tests that need particular contents.
//
////////////////////////////////////////////////////////////////////////////////

class VectorHexSource : public IDxuiHexSource
{
public:
    explicit VectorHexSource (const char * text) : m_bytes (text, text + strlen (text)) {}

    uint64_t  GetByteCount() const override { return m_bytes.size(); }

    void  ReadBytes (uint64_t offset, std::span<uint8_t> out) const override
    {
        std::copy_n (m_bytes.begin() + (ptrdiff_t) offset, out.size(), out.begin());
    }

private:
    std::vector<uint8_t>  m_bytes;
};





////////////////////////////////////////////////////////////////////////////////
//
//  TipHexSource
//
//  Bytes whose tip is their address, counted from a base, as a debugger's
//  memory window gives it.
//
////////////////////////////////////////////////////////////////////////////////

class TipHexSource : public CountingHexSource
{
public:
    TipHexSource (uint64_t count, uint64_t base) : CountingHexSource (count), m_base (base) {}

    bool  TryGetByteTip (uint64_t offset, std::wstring & tip) const override
    {
        tip = std::format (L"${:04X}", m_base + offset);
        return true;
    }

private:
    uint64_t  m_base = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHexViewTests
//
//  Which byte a point selects, where each byte is drawn in either column, what
//  a regrouping does to a selection, and where the keys take the caret. The
//  cell is 8 by 16 DIPs and the view is 800 by 320, so a row is 20 cells tall
//  and the column arithmetic reads directly.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DxuiHexViewTests)
{
public:

    static constexpr int  kCellW = 8;
    static constexpr int  kCellH = 16;

    //  Cells the offset column and the gutter spend before the hex column,
    //  for a source whose last address fits in four digits.
    static constexpr int  kHexStart = 4 + DxuiHexView::kGutterCells;


    static void  LayOut (DxuiHexView & view)
    {
        DxuiDpiScaler  scaler;

        scaler.SetDpi (96);
        view.SetCellSizeDip (kCellW, kCellH);
        view.Layout (RECT { 0, 0, 800, 320 }, scaler);
    }


    static DxuiMouseEvent  MakeMouse (DxuiMouseEventKind kind, int x, int y)
    {
        DxuiMouseEvent  ev;

        ev.kind        = kind;
        ev.button      = DxuiMouseButton::Left;
        ev.positionDip = POINT { x, y };
        return ev;
    }


    static DxuiKeyEvent  MakeKey (WPARAM vk, bool shift = false, bool ctrl = false)
    {
        DxuiKeyEvent  ev;

        ev.kind  = DxuiKeyEventKind::Down;
        ev.vk    = vk;
        ev.shift = shift;
        ev.ctrl  = ctrl;
        return ev;
    }


    TEST_METHOD (Paint_AStyledByteIsDrawnWithItsFillInkAndWeight)
    {
        VectorHexSource       source ("ABCD");
        DxuiHexView           view;
        DxuiDarkTheme         theme;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        int                   styled = 0;



        view.SetSource    (&source);
        LayOut (view);
        view.SetByteStyle ([] (uint64_t offset, uint8_t mark, bool isSelected, DxuiHexViewTypes::Column column, DxuiHexViewTypes::ByteStyle & outStyle)
        {
            (void) mark;
            (void) isSelected;
            (void) column;

            outStyle.fill   = 0xFF102030;
            outStyle.ink    = 0xFFA0B0C0;
            outStyle.isBold = true;

            return offset == 1;
        });

        view.Paint (painter, text, theme);

        for (const RecordedTextCall & call : text.Calls())
        {
            styled += (call.text == L"42" || call.text == L"B") && call.argb == 0xFFA0B0C0 && call.weight == DxuiFontWeight::Bold ? 1 : 0;
        }

        Assert::AreEqual (2, styled, L"the byte's digits and its character are drawn its way");
    }


    TEST_METHOD (RowCount_CountsAPartialLastRow)
    {
        CountingHexSource  source (33);
        DxuiHexView        view;


        view.SetSource (&source);
        LayOut (view);

        Assert::AreEqual (uint64_t (3), view.GetRowCount(),
            L"Thirty-three bytes are two full rows and one byte");
        Assert::AreEqual (20, view.GetRowCap(),
            L"320 DIPs of height at 16 DIPs a row shows twenty rows");
    }


    TEST_METHOD (ByteRect_HexColumnSpacesEveryByteAtGroupingOne)
    {
        CountingHexSource  source (256);
        DxuiHexView        view;
        RECT               first  = {};
        RECT               sixth  = {};


        view.SetSource (&source);
        LayOut (view);

        first = view.GetByteRect (0, DxuiHexView::Column::Hex);
        sixth = view.GetByteRect (5, DxuiHexView::Column::Hex);

        Assert::AreEqual ((LONG) (kHexStart * kCellW), first.left,
            L"The first byte follows the offset column and its gutter");
        Assert::AreEqual ((LONG) (2 * kCellW), first.right - first.left,
            L"A byte is two hex digits wide");
        Assert::AreEqual ((LONG) ((kHexStart + 15) * kCellW), sixth.left,
            L"At a grouping of one every byte costs three cells");
    }


    TEST_METHOD (ByteRect_GroupingOfFourClosesTheGapsInsideAGroup)
    {
        CountingHexSource  source (256);
        DxuiHexView        view;
        RECT               sixth = {};


        view.SetSource (&source);
        LayOut (view);

        Assert::IsTrue (view.SetGrouping (4),
            L"Four divides a sixteen-byte row");

        sixth = view.GetByteRect (5, DxuiHexView::Column::Hex);

        Assert::AreEqual ((LONG) ((kHexStart + 13) * kCellW), sixth.left,
            L"Byte five is the second byte of the second value, whose little-endian digits put it second from the right");
    }


    TEST_METHOD (Values_AFourByteUnsignedValueIsOneLittleEndianNumber)
    {
        CountingHexSource  source (256);
        DxuiHexView        view;
        RECT               rect = {};


        view.SetSource (&source);
        LayOut (view);

        Assert::IsTrue (view.SetGrouping (4), L"Four divides a sixteen-byte row");
        view.SetValueFormat (DxuiHexView::ValueFormat::Unsigned);

        Assert::AreEqual (std::wstring (L"50462976"), view.GetHexFor (0, 4),
            L"Bytes 00 01 02 03 are the number $03020100");

        rect = view.GetByteRect (5, DxuiHexView::Column::Hex);

        Assert::AreEqual ((LONG) ((kHexStart + 11) * kCellW), rect.left,
            L"The second value starts ten digits and a space in");
        Assert::AreEqual ((LONG) (10 * kCellW), rect.right - rect.left,
            L"and each of its bytes is the whole value");
    }


    TEST_METHOD (Values_SignedReadsTheHighBitAsTheSign)
    {
        CountingHexSource  source (256);
        DxuiHexView        view;


        view.SetSource (&source);
        LayOut (view);
        view.SetValueFormat (DxuiHexView::ValueFormat::Signed);

        Assert::AreEqual (std::wstring (L"-1"), view.GetHexFor (0xFF, 1),
            L"$FF is minus one");
        Assert::AreEqual (std::wstring (L"127"), view.GetHexFor (0x7F, 1),
            L"and $7F is the largest positive byte");
    }


    TEST_METHOD (Scrolling_ARowWiderThanTheViewScrollsToTheTextColumn)
    {
        CountingHexSource  source (4096);
        DxuiHexView        view;
        DxuiDpiScaler      scaler;
        RECT               rect  = {};


        scaler.SetDpi (96);
        view.SetSource (&source);
        view.SetCellSizeDip (kCellW, kCellH);
        view.Layout (RECT { 0, 0, 200, 320 }, scaler);

        Assert::IsTrue (view.IsHorzScrollbarVisible(),
            L"Sixteen bytes and their characters do not fit in 200 DIPs");

        view.SetActiveColumn (DxuiHexView::Column::Text);
        view.GoToOffset (15);

        rect = view.GetByteRect (15, DxuiHexView::Column::Text);

        Assert::IsTrue (view.GetLeftPx() > 0,
            L"Going to the row's last character scrolls sideways");
        Assert::IsTrue (rect.right <= 190,
            L"and brings its cell inside the view, clear of the scrollbar");
    }


    TEST_METHOD (LineMode_BreaksRowsAtLineEndsAndNumbersTheLines)
    {
        VectorHexSource         source ("AB\nCDE\r\nF");
        DxuiHexView             view;
        DxuiHexView::HitResult  hit;
        RECT                    rect  = {};
        int                     start = 4 + DxuiHexView::kGutterCells;


        view.SetSource (&source);
        view.SetShowValues (false);
        view.SetBreakLines (true);
        LayOut (view);

        Assert::AreEqual (uint64_t (3), view.GetRowCount(),
            L"A line feed, a carriage return and line feed, and the unended last line are three rows");

        rect = view.GetByteRect (3, DxuiHexView::Column::Text);

        Assert::AreEqual ((LONG) kCellH, rect.top,        L"C starts the second row");
        Assert::AreEqual ((LONG) (start * kCellW), rect.left, L"at the text column's first cell");

        hit = view.HitTestPoint (POINT { (start + 5) * kCellW, 2 * kCellH });

        Assert::IsTrue   (hit.hit, L"A point past the end of a row still lands on it");
        Assert::AreEqual (uint64_t (8), hit.offset, L"on its last character, F");
    }


    TEST_METHOD (Columns_AutoFitsTheValuesTheWidthHolds)
    {
        CountingHexSource  source (256);
        DxuiHexView        view;


        view.SetSource (&source);
        view.SetColumns (0);
        LayOut (view);

        //  790 DIPs past the scrollbar is 98 cells: six for the offsets and
        //  their gutter, one more for the text column's gutter less the space
        //  after the last value, and four for each byte shown both ways.
        Assert::AreEqual (22, view.GetBytesPerRow(),
            L"Twenty-two single bytes fit in eight hundred DIPs");

        view.SetShowValues (false);

        Assert::AreEqual (92, view.GetBytesPerRow(),
            L"Without values, only the characters take room");
    }


    //  A row of one color goes out in one draw: its values, the spaces
    //  between them, the gutter and its characters, from the hex column's
    //  first cell.
    TEST_METHOD (Paint_DrawsARowOfOneColorAsOneRun)
    {
        VectorHexSource       source ("ABCD");
        DxuiHexView           view;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        int                   runs = 0;


        view.SetSource      (&source);
        view.SetBytesPerRow (4);
        LayOut (view);

        view.Paint (painter, text, theme);

        for (const RecordedTextCall & call : text.Calls())
        {
            if (call.kind == RecordedTextKind::DrawString && call.text == L"41 42 43 44  ABCD")
            {
                runs++;
                Assert::AreEqual ((float) view.GetByteRect (0, DxuiHexView::Column::Hex).left, call.x, L"from the hex column");
            }
        }

        Assert::AreEqual (1, runs, L"the row is one draw");
    }

    TEST_METHOD (SetGrouping_RefusesWhatTheRowDoesNotDivide)
    {
        DxuiHexView  view;


        view.SetBytesPerRow (12);

        Assert::IsFalse (view.SetGrouping (8),
            L"Eight would leave a half group at the end of a twelve-byte row");
        Assert::AreEqual (1, view.GetGrouping(),
            L"A refused grouping leaves the one in force");
    }


    TEST_METHOD (ByteRect_TextColumnIsOneCellABytePastTheHexColumn)
    {
        CountingHexSource  source (256);
        DxuiHexView        view;
        RECT               rect  = {};
        int                start = kHexStart + (16 * 2) + 15 + DxuiHexView::kGutterCells;


        view.SetSource (&source);
        LayOut (view);

        rect = view.GetByteRect (3, DxuiHexView::Column::Text);

        Assert::AreEqual ((LONG) ((start + 3) * kCellW), rect.left,
            L"The text column is one cell a byte");
        Assert::AreEqual ((LONG) kCellW, rect.right - rect.left,
            L"A character is one cell wide");
    }


    TEST_METHOD (HitTest_TheSpaceAfterAByteBelongsToThatByte)
    {
        CountingHexSource        source (256);
        DxuiHexView              view;
        DxuiHexView::HitResult   onDigit;
        DxuiHexView::HitResult   onSpace;


        view.SetSource (&source);
        LayOut (view);

        onDigit = view.HitTestPoint (POINT { kHexStart * kCellW, 0 });
        onSpace = view.HitTestPoint (POINT { (kHexStart + 2) * kCellW, 0 });

        Assert::IsTrue (onDigit.hit && onSpace.hit,
            L"Both points are inside the hex column");
        Assert::AreEqual (uint64_t (0), onDigit.offset,
            L"The first two cells are byte zero");
        Assert::AreEqual (uint64_t (0), onSpace.offset,
            L"The space after byte zero is still byte zero, so a drag never stalls");
    }


    TEST_METHOD (HitTest_TextColumnReportsItsOwnColumn)
    {
        CountingHexSource       source (256);
        DxuiHexView             view;
        DxuiHexView::HitResult  hit;
        int                     start = kHexStart + (16 * 2) + 15 + DxuiHexView::kGutterCells;


        view.SetSource (&source);
        LayOut (view);

        hit = view.HitTestPoint (POINT { (start + 7) * kCellW, kCellH });

        Assert::IsTrue (hit.hit, L"The point is inside the text column");
        Assert::AreEqual (uint64_t (16 + 7), hit.offset,
            L"The second row's eighth character is byte twenty-three");
        Assert::IsTrue (hit.column == DxuiHexView::Column::Text,
            L"A point in the text column reports the text column");
    }


    TEST_METHOD (HitTest_PastTheLastByteOfAShortRowLandsOnTheLastByte)
    {
        CountingHexSource       source (20);
        DxuiHexView             view;
        DxuiHexView::HitResult  hit;


        view.SetSource (&source);
        LayOut (view);

        hit = view.HitTestPoint (POINT { (kHexStart + 30) * kCellW, kCellH });

        Assert::IsTrue (hit.hit, L"The row is there even where its bytes are not");
        Assert::AreEqual (uint64_t (19), hit.offset,
            L"Dragging past the end of the file stops on its last byte");
    }


    TEST_METHOD (Selection_LightsTheSameRunInBothColumns)
    {
        CountingHexSource  source (256);
        DxuiHexView        view;


        view.SetSource (&source);
        LayOut (view);

        view.SelectByte (4, DxuiHexView::Column::Hex);
        view.ExtendSelectionTo (20);

        Assert::AreEqual (uint64_t (17), view.GetSelectionCount(),
            L"Four through twenty inclusive is seventeen bytes");
        Assert::IsTrue (view.IsByteSelected (16),
            L"A run crossing a row boundary keeps going on the next row");
        Assert::IsFalse (view.IsByteSelected (21),
            L"The byte past the moving end is not in the run");

        Assert::IsTrue (view.GetByteRect (16, DxuiHexView::Column::Hex).right > 0,
            L"The run has a place in the hex column");
        Assert::IsTrue (view.GetByteRect (16, DxuiHexView::Column::Text).right > 0,
            L"and the same bytes have a place in the text column");
    }


    TEST_METHOD (Selection_SurvivesARegrouping)
    {
        CountingHexSource  source (256);
        DxuiHexView        view;
        RECT               before = {};
        RECT               after  = {};


        view.SetSource (&source);
        LayOut (view);

        view.SelectByte (4, DxuiHexView::Column::Hex);
        view.ExtendSelectionTo (15);

        before = view.GetByteRect (15, DxuiHexView::Column::Hex);

        Assert::IsTrue (view.SetGrouping (8), L"Eight divides a sixteen-byte row");

        after = view.GetByteRect (15, DxuiHexView::Column::Hex);

        Assert::AreEqual (uint64_t (12), view.GetSelectionCount(),
            L"Regrouping moves the digits, not the selection");
        Assert::IsTrue (after.left < before.left,
            L"A wider group spends fewer spaces, so the byte moves left");
    }


    TEST_METHOD (Selection_ExtendingBackwardsKeepsTheAnchor)
    {
        CountingHexSource  source (256);
        DxuiHexView        view;


        view.SetSource (&source);
        LayOut (view);

        view.SelectByte (10, DxuiHexView::Column::Hex);
        view.ExtendSelectionTo (2);

        Assert::AreEqual (uint64_t (2),  view.GetSelectionFirst(), L"The run runs from where it ends");
        Assert::AreEqual (uint64_t (10), view.GetSelectionLast(),  L"to where it began");
        Assert::AreEqual (uint64_t (10), view.GetSelectionAnchor(),
            L"The anchor stays where the run was started");
    }


    TEST_METHOD (Selection_WithTheValuesHiddenCopiesTheText)
    {
        CountingHexSource  source (256);
        DxuiHexView        view;


        view.SetSource (&source);
        view.SetShowValues (false);
        LayOut (view);

        view.OnFocusEntered (true);
        view.SelectByte (0x41, DxuiHexView::Column::Hex);
        view.ExtendSelectionTo (0x42);

        Assert::AreEqual (std::wstring (L"AB"), view.GetSelectionText(),
            L"With the hex column hidden, a copy is the text, not hex digits");
    }


    TEST_METHOD (Mouse_DragSelectsFromPressToRelease)
    {
        CountingHexSource  source (256);
        DxuiHexView        view;
        int                textStart = kHexStart + (16 * 2) + 15 + DxuiHexView::kGutterCells;


        view.SetSource (&source);
        LayOut (view);

        Assert::IsTrue (view.OnMouse (MakeMouse (DxuiMouseEventKind::Down, kHexStart * kCellW, 0)),
            L"A press in the hex column is the view's");
        Assert::IsTrue (view.IsDragging(), L"and starts a drag");

        view.OnMouse (MakeMouse (DxuiMouseEventKind::Move, (textStart + 5) * kCellW, kCellH));
        view.OnMouse (MakeMouse (DxuiMouseEventKind::Up, (textStart + 5) * kCellW, kCellH));

        Assert::IsFalse (view.IsDragging(), L"Releasing ends the drag");
        Assert::AreEqual (uint64_t (0),  view.GetSelectionFirst(), L"The run starts where the press landed");
        Assert::AreEqual (uint64_t (21), view.GetSelectionLast(),
            L"and ends on the byte under the release, even in the other column");
        Assert::IsTrue (view.GetActiveColumn() == DxuiHexView::Column::Hex,
            L"The active column is the one the press landed in, not the one the drag ended in");
    }


    TEST_METHOD (Mouse_ShiftClickExtendsInsteadOfStartingOver)
    {
        CountingHexSource  source (256);
        DxuiHexView        view;
        DxuiMouseEvent     shiftClick = MakeMouse (DxuiMouseEventKind::Down, (kHexStart + 9) * kCellW, 0);


        view.SetSource (&source);
        LayOut (view);

        view.OnMouse (MakeMouse (DxuiMouseEventKind::Down, kHexStart * kCellW, 0));
        view.OnMouse (MakeMouse (DxuiMouseEventKind::Up, kHexStart * kCellW, 0));

        shiftClick.shift = true;
        view.OnMouse (shiftClick);

        Assert::AreEqual (uint64_t (4), view.GetSelectionCount(),
            L"Shift with a click takes the run out to the byte clicked");
    }


    TEST_METHOD (Keys_ArrowsWalkAByteAndARow)
    {
        CountingHexSource  source (256);
        DxuiHexView        view;


        view.SetSource (&source);
        LayOut (view);
        view.SelectByte (0, DxuiHexView::Column::Hex);

        view.OnKey (MakeKey (VK_RIGHT));
        Assert::AreEqual (uint64_t (1), view.GetCaret(), L"Right is one byte on");

        view.OnKey (MakeKey (VK_DOWN));
        Assert::AreEqual (uint64_t (17), view.GetCaret(), L"Down is a row on");

        view.OnKey (MakeKey (VK_UP));
        Assert::AreEqual (uint64_t (1), view.GetCaret(), L"and up is a row back");

        Assert::AreEqual (uint64_t (1), view.GetSelectionCount(),
            L"Walking without Shift moves a one-byte selection along");
    }


    TEST_METHOD (Keys_ShiftEndTakesTheRunToTheEndOfTheRow)
    {
        CountingHexSource  source (256);
        DxuiHexView        view;


        view.SetSource (&source);
        LayOut (view);
        view.SelectByte (20, DxuiHexView::Column::Hex);

        view.OnKey (MakeKey (VK_END, true));

        Assert::AreEqual (uint64_t (20), view.GetSelectionFirst(), L"The run starts where the caret was");
        Assert::AreEqual (uint64_t (31), view.GetSelectionLast(),  L"and reaches the last byte of that row");

        view.OnKey (MakeKey (VK_END, true, true));

        Assert::AreEqual (uint64_t (255), view.GetSelectionLast(),
            L"Ctrl with End reaches the last byte of the whole source");
    }


    TEST_METHOD (Keys_CtrlATakesEverything)
    {
        CountingHexSource  source (100);
        DxuiHexView        view;


        view.SetSource (&source);
        LayOut (view);

        view.OnKey (MakeKey ('A', false, true));

        Assert::AreEqual (uint64_t (100), view.GetSelectionCount(),
            L"Ctrl+A is the whole source");
    }


    TEST_METHOD (Keys_ArrowsStopAtBothEnds)
    {
        CountingHexSource  source (40);
        DxuiHexView        view;


        view.SetSource (&source);
        LayOut (view);

        view.SelectByte (0, DxuiHexView::Column::Hex);
        view.OnKey (MakeKey (VK_LEFT));
        Assert::AreEqual (uint64_t (0), view.GetCaret(), L"The caret does not walk off the front");

        view.SelectByte (39, DxuiHexView::Column::Hex);
        view.OnKey (MakeKey (VK_RIGHT));
        Assert::AreEqual (uint64_t (39), view.GetCaret(), L"nor off the end");

        view.OnKey (MakeKey (VK_DOWN));
        Assert::AreEqual (uint64_t (39), view.GetCaret(),
            L"and down from the last row stays put rather than leaving the source");
    }


    TEST_METHOD (Scrolling_EnsureByteVisibleMovesTheLeastItCan)
    {
        CountingHexSource  source (16 * 100);
        DxuiHexView        view;


        view.SetSource (&source);
        LayOut (view);

        Assert::AreEqual (uint64_t (80), view.GetMaxTopRow(),
            L"A hundred rows in a twenty-row view leaves eighty to scroll");

        view.EnsureByteVisible (20 * 16);

        Assert::AreEqual (uint64_t (1), view.GetTopRow(),
            L"The row below the last visible one costs one row of scrolling");

        view.EnsureByteVisible (0);

        Assert::AreEqual (uint64_t (0), view.GetTopRow(),
            L"and going back to the front scrolls back to it");
    }


    TEST_METHOD (Scrolling_WheelMovesThreeRowsAndStopsAtTheEnd)
    {
        CountingHexSource  source (16 * 100);
        DxuiHexView        view;
        DxuiMouseEvent     wheel = MakeMouse (DxuiMouseEventKind::Wheel, 0, 0);


        view.SetSource (&source);
        LayOut (view);

        wheel.wheelDelta = -1.0f;
        view.OnMouse (wheel);

        Assert::AreEqual (uint64_t (3), view.GetTopRow(),
            L"A notch down is three rows down");

        wheel.wheelDelta = -100.0f;
        view.OnMouse (wheel);

        Assert::AreEqual (view.GetMaxTopRow(), view.GetTopRow(),
            L"and the wheel stops where the last row does");
    }


    TEST_METHOD (Offsets_EightDigitsOnceTheLastAddressOutgrowsFour)
    {
        CountingHexSource  shortSource (256);
        CountingHexSource  longSource (0x20000);
        DxuiHexView        view;
        RECT               narrow = {};
        RECT               wide   = {};


        view.SetSource (&shortSource);
        LayOut (view);
        narrow = view.GetRowOffsetRect (0);

        view.SetSource (&longSource);
        LayOut (view);
        wide = view.GetRowOffsetRect (0);

        Assert::AreEqual ((LONG) (4 * kCellW), narrow.right - narrow.left,
            L"A 256-byte file labels its rows in four digits");
        Assert::AreEqual ((LONG) (8 * kCellW), wide.right - wide.left,
            L"and a source past sixteen bits labels them in eight");
    }


    TEST_METHOD (Origin_ShiftsWhatTheOffsetColumnHasToHold)
    {
        CountingHexSource  source (0x100);
        DxuiHexView        view;
        RECT               rect = {};


        view.SetSource (&source);
        view.SetOriginAddress (0xFFF0);
        LayOut (view);

        rect = view.GetRowOffsetRect (0);

        Assert::AreEqual ((LONG) (8 * kCellW), rect.right - rect.left,
            L"256 bytes from $FFF0 run past sixteen bits, so the column widens");
    }


    //  A machine's 64K wraps: rows started partway along it keep its four
    //  digits, and the row that runs past $FFFF is labeled from $0000 again.
    TEST_METHOD (AddressSpace_WrapsTheLabelsAndKeepsItsDigits)
    {
        CountingHexSource     source (0x10000);
        DxuiHexView           view;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        RECT                  rect    = {};
        bool                  wrapped = false;


        view.SetSource        (&source);
        view.SetOriginAddress (0xFFF8);
        view.SetAddressSpace  (0x10000);
        LayOut (view);

        rect = view.GetRowOffsetRect (0);

        Assert::AreEqual ((LONG) (4 * kCellW), rect.right - rect.left,
            L"64K from $FFF8 wraps, so the column stays four digits");

        view.Paint (painter, text, theme);

        for (const RecordedTextCall & call : text.Calls())
        {
            wrapped = wrapped || call.text == L"0008";
        }

        Assert::IsTrue (wrapped, L"the second row, past $FFFF, is $0008");
    }


    TEST_METHOD (Source_ChangingItDropsTheOldSelection)
    {
        CountingHexSource  first  (256);
        CountingHexSource  second (16);
        DxuiHexView        view;


        view.SetSource (&first);
        LayOut (view);
        view.SelectByte (200, DxuiHexView::Column::Hex);

        view.SetSource (&second);

        Assert::IsFalse (view.HasSelection(),
            L"A selection of bytes that are gone is not a selection");
        Assert::AreEqual (uint64_t (0), view.GetTopRow(),
            L"and the view is back at the top of the new bytes");
    }


    TEST_METHOD (Paint_ReadsOnlyTheRowsItDraws)
    {
        CountingHexSource     source (64 * 1024);
        DxuiHexView           view;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;


        view.SetSource (&source);
        LayOut (view);
        view.Paint (painter, text, theme);

        Assert::AreEqual (uint64_t (20 * 16), source.GetBytesRead(),
            L"A screenful is twenty rows of sixteen bytes, whatever the source holds");

        view.SetTopRow (1000);
        view.Paint (painter, text, theme);

        Assert::AreEqual (uint64_t (2 * 20 * 16), source.GetBytesRead(),
            L"and scrolling deep into 64 KB costs another screenful, not a scan");
    }


    TEST_METHOD (Paint_AMachinesMemoryAtItsOwnOriginCostsAScreenful)
    {
        CountingHexSource     source (64 * 1024);
        DxuiHexView           view;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        RECT                  rect  = {};


        //  The debugger's use case: a whole address space, labeled from the
        //  machine's start address rather than zero.
        view.SetSource (&source);
        view.SetOriginAddress (0xC000);
        LayOut (view);

        view.Paint (painter, text, theme);

        Assert::AreEqual (uint64_t (20 * 16), source.GetBytesRead(),
            L"64 KB costs one screenful to draw, whatever the origin");

        rect = view.GetRowOffsetRect (0);

        Assert::AreEqual ((LONG) (8 * kCellW), rect.right - rect.left,
            L"$C000 plus 64 KB runs past sixteen bits, so the offsets are eight digits");

        view.GoToOffset (0x8000);
        view.Paint (painter, text, theme);

        Assert::AreEqual (uint64_t (2 * 20 * 16), source.GetBytesRead(),
            L"and jumping into the middle of it costs another screenful, not a scan");
        Assert::AreEqual (std::wstring (L"0001"), view.GetHexFor (0x8000, 2),
            L"The bytes read are the ones at that offset, counted from the source's own start");
    }


    //  With the focus, the caret is drawn in the accent only in the column
    //  the keys act in. Its twin in the other column is drawn as a selection.
    TEST_METHOD (Paint_DrawsTheCaretInTheAccentInTheKeysColumnOnly)
    {
        CountingHexSource     source (256);
        DxuiHexView           view;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;



        view.SetSource (&source);
        LayOut (view);
        view.SelectByte (3, DxuiHexView::Column::Hex);
        view.OnFocusChanged (true);

        for (DxuiHexView::Column column : { DxuiHexView::Column::Hex, DxuiHexView::Column::Text })
        {
            int  accents = 0;
            int  twins   = 0;



            view.SetActiveColumn (column);
            text.Reset();
            view.Paint (painter, text, theme);

            for (const RecordedTextCall & call : text.Calls())
            {
                accents += (call.kind == RecordedTextKind::FillRect && call.argb == theme.Accent()) ? 1 : 0;
                twins   += (call.kind == RecordedTextKind::FillRect && call.argb == DxuiHexView::GetSelectionFill (theme)) ? 1 : 0;
            }

            Assert::AreEqual (1, accents, L"one accent cell, in the keys' column");
            Assert::AreEqual (1, twins,   L"and its twin drawn as a selection");
        }
    }


    //  A marked byte on a fill gets a box in its mark's color in both
    //  columns. A marked byte with no fill and a filled byte with no mark
    //  don't.
    TEST_METHOD (Paint_BoxesTheOutlinedMarkOnAFill)
    {
        static constexpr uint32_t  kRed  = 0xFFFF9F9D;
        static constexpr uint32_t  kBlue = 0xFF344A59;
        MarkedHexSource       source (256);
        DxuiHexView           view;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        int                   edges = 0;



        view.SetSource (&source);
        LayOut (view);
        view.SetMarkColor    ([] (uint8_t mark, uint32_t & outArgb) { outArgb = kRed; return mark == 1; });
        view.SetByteFill     ([] (uint64_t offset) -> uint32_t { return (offset == 3 || offset == 5) ? kBlue : 0; });
        view.SetOutlinedMark (1);
        view.Paint (painter, text, theme);

        for (const RecordedTextCall & call : text.Calls())
        {
            edges += (call.kind == RecordedTextKind::FillRect && call.argb == kRed) ? 1 : 0;
        }

        Assert::AreEqual (8, edges, L"four edges around byte 3, in each column");

        for (const RecordedTextCall & call : text.Calls())
        {
            Assert::IsFalse (call.kind != RecordedTextKind::FillRect && call.argb == kRed && call.text.find (L"03") != std::wstring::npos, L"byte 3's digits are in the ordinary ink");
        }
    }


    TEST_METHOD (Paint_LightsTheSelectionInBothColumns)
    {
        CountingHexSource     source (256);
        DxuiHexView           view;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        int                   fills = 0;


        view.SetSource (&source);
        LayOut (view);
        view.SelectByte (3, DxuiHexView::Column::Hex);
        view.ExtendSelectionTo (5);
        view.Paint (painter, text, theme);

        for (const RecordedTextCall & call : text.Calls())
        {
            if ((call.kind == RecordedTextKind::FillRect) && (call.argb == DxuiHexView::GetSelectionFill (theme)))
            {
                fills++;
            }
        }

        Assert::AreEqual (2, fills,
            L"Three selected bytes in a row are lit by one fill under each column");
    }


    TEST_METHOD (Text_AppleHighBitDecodesBothHalvesTheSameWay)
    {
        CountingHexSource  source (256);
        DxuiHexView        view;


        view.SetSource (&source);
        LayOut (view);

        view.SetTextEncoding (DxuiHexView::TextEncoding::Ascii);
        Assert::AreEqual (std::wstring (L"AB"), view.GetTextFor (0x41, 2),
            L"Plain text reads as itself");
        Assert::AreEqual (std::wstring (L".."), view.GetTextFor (0xC1, 2),
            L"and a byte with the high bit set is not a character it can show");

        view.SetTextEncoding (DxuiHexView::TextEncoding::AppleHighBit);
        Assert::AreEqual (std::wstring (L"AB"), view.GetTextFor (0xC1, 2),
            L"Apple text is the same letters with the high bit set");
        Assert::AreEqual (std::wstring (L"AB"), view.GetTextFor (0x41, 2),
            L"and the inverse half of the set decodes to the same letters");
    }


    TEST_METHOD (Text_DosAndWindowsDecodeTheUpperHalfThroughTheirCodePages)
    {
        CountingHexSource  source (256);
        DxuiHexView        view;


        view.SetSource (&source);
        LayOut (view);

        view.SetTextEncoding (DxuiHexView::TextEncoding::Dos);
        Assert::AreEqual (std::wstring (L"\x2500\x253C"), view.GetTextFor (0xC4, 2),
            L"DOS text draws its box characters");
        Assert::AreEqual (std::wstring (L"AB"), view.GetTextFor (0x41, 2),
            L"and ASCII as itself");
        Assert::AreEqual (std::wstring (L"\x25BA"), view.GetTextFor (0x10, 1),
            L"and a control code as the symbol DOS draws for it");
        Assert::AreEqual (std::wstring (L" "), view.GetTextFor (0x0C, 1),
            L"but a page break as a blank");

        view.SetTextEncoding (DxuiHexView::TextEncoding::Windows);
        Assert::AreEqual (std::wstring (L"\x00E9\x00EA"), view.GetTextFor (0xE9, 2),
            L"Windows text draws its accented letters");
        Assert::AreEqual (std::wstring (L"."), view.GetTextFor (0x81, 1),
            L"and a byte the code page leaves undefined as a period");
    }


    TEST_METHOD (Hex_CopiesTheDigitsWithoutTheSpacingBetweenBytes)
    {
        CountingHexSource  source (256);
        DxuiHexView        view;


        view.SetSource (&source);
        LayOut (view);

        Assert::AreEqual (std::wstring (L"10111213"), view.GetHexFor (0x10, 4),
            L"The spacing drawn between bytes is not copied");

        Assert::IsTrue (view.SetGrouping (2), L"Two divides a sixteen-byte row");

        Assert::AreEqual (std::wstring (L"10111213"), view.GetHexFor (0x10, 4),
            L"whatever the grouping");
    }


    TEST_METHOD (ActiveColumn_FollowsTheColumnClickedIn)
    {
        CountingHexSource  source (256);
        DxuiHexView        view;
        int                textStart = kHexStart + (16 * 2) + 15 + DxuiHexView::kGutterCells;


        view.SetSource (&source);
        LayOut (view);

        Assert::IsTrue (view.GetActiveColumn() == DxuiHexView::Column::Hex,
            L"A view opens in the hex column");

        view.OnMouse (MakeMouse (DxuiMouseEventKind::Down, (textStart + 2) * kCellW, 0));

        Assert::IsTrue (view.GetActiveColumn() == DxuiHexView::Column::Text,
            L"Clicking the characters moves the user into the text column");
    }


    TEST_METHOD (SelectAll_TakesEveryByteAndMeansTheActiveColumn)
    {
        CountingHexSource  source (4);
        DxuiHexView        view;
        int                textStart = kHexStart + (16 * 2) + 15 + DxuiHexView::kGutterCells;


        view.SetSource (&source);
        LayOut (view);

        view.OnKey (MakeKey ('A', false, true));

        Assert::AreEqual (uint64_t (4), view.GetSelectionCount(),
            L"Ctrl+A is every byte whichever column it is pressed in");
        Assert::AreEqual (std::wstring (L"00010203"), view.GetSelectionText(),
            L"and in the hex column it means the digits");

        view.OnMouse (MakeMouse (DxuiMouseEventKind::Down, textStart * kCellW, 0));
        view.OnKey (MakeKey ('A', false, true));

        Assert::AreEqual (std::wstring (L"....", 4), view.GetSelectionText(),
            L"and in the text column the same run means the characters");
    }


    TEST_METHOD (Copy_YieldsWhicheverFormTheUserIsWorkingIn)
    {
        CountingHexSource  source (256);
        DxuiHexView        view;
        int                textStart = kHexStart + (16 * 2) + 15 + DxuiHexView::kGutterCells;


        view.SetSource (&source);
        LayOut (view);

        view.SelectByte (0x41, DxuiHexView::Column::Hex);
        view.ExtendSelectionTo (0x43);

        Assert::AreEqual (std::wstring (L"414243"), view.GetSelectionText(),
            L"A run selected in the hex column copies as digits");

        view.OnMouse (MakeMouse (DxuiMouseEventKind::Down, textStart * kCellW, 0));
        view.SelectByte (0x41, DxuiHexView::Column::Text);
        view.ExtendSelectionTo (0x43);

        Assert::AreEqual (std::wstring (L"ABC"), view.GetSelectionText(),
            L"and the same run selected in the text column copies as characters");

        view.ClearSelection();

        Assert::AreEqual (std::wstring(), view.GetSelectionText(),
            L"Nothing selected copies nothing, so Ctrl+C cannot wipe the clipboard");
    }


    TEST_METHOD (RightClick_KeepsASelectionItLandsInside_AndLeavesTheMenuToTheRelease)
    {
        CountingHexSource               source (256);
        DxuiHexView                     view;
        IDxuiControl                  & control = view;
        DxuiMouseEvent                  click   = MakeMouse (DxuiMouseEventKind::Down, (kHexStart + 12) * kCellW, 0);
        DxuiContextMenuRequest          request;
        std::vector<DxuiPopupMenuItem>  items;
        POINT                           at      = {};


        view.SetSource (&source);
        LayOut (view);

        view.SelectByte (2, DxuiHexView::Column::Hex);
        view.ExtendSelectionTo (8);

        click.button = DxuiMouseButton::Right;
        view.OnMouse (click);

        Assert::AreEqual (uint64_t (7), view.GetSelectionCount(),
            L"A right-click inside the run leaves it alone");

        click.kind = DxuiMouseEventKind::Up;
        Assert::IsFalse (view.OnMouse (click), L"The release is left to the window");

        request.pointPx = click.positionDip;
        Assert::IsTrue   (control.TryGetContextMenu (request, items, at));
        Assert::IsFalse  (items.empty());
        Assert::AreEqual (click.positionDip.x, at.x, L"At the pointer");

        click.kind        = DxuiMouseEventKind::Down;
        click.positionDip = POINT { (kHexStart + 45) * kCellW, 0 };
        view.OnMouse (click);

        Assert::AreEqual (uint64_t (1), view.GetSelectionCount(),
            L"A right-click outside it selects what it landed on instead");
    }


    TEST_METHOD (MenuKey_OpensTheMenuUnderTheCaretsByte)
    {
        CountingHexSource               source (256);
        DxuiHexView                     view;
        IDxuiControl                  & control = view;
        DxuiContextMenuRequest          request;
        std::vector<DxuiPopupMenuItem>  items;
        POINT                           at      = {};
        RECT                            cell    = {};


        view.SetSource (&source);
        LayOut (view);
        view.SelectByte (0x21, DxuiHexView::Column::Hex);

        cell               = view.GetByteRect (0x21, DxuiHexView::Column::Hex);
        request.isKeyboard = true;

        Assert::IsTrue   (control.TryGetContextMenu (request, items, at));
        Assert::IsFalse  (items.empty());
        Assert::AreEqual (cell.left,   at.x);
        Assert::AreEqual (cell.bottom, at.y);
    }


    TEST_METHOD (ContextMenu_IsTheViewsChoicesThenTheHostsItems)
    {
        CountingHexSource               source (256);
        DxuiHexView                     view;
        std::vector<DxuiPopupMenuItem>  items;
        std::shared_ptr<DxuiCommand>    goTo = std::make_shared<DxuiCommand>();
        const DxuiPopupMenuItem *       columns = nullptr;


        goTo->label = L"&Go to...";
        view.SetSource (&source);
        view.SetOnBuildContextMenu ([&goTo] (std::vector<DxuiPopupMenuItem> & menu) { menu.push_back (DxuiPopupMenuItem::ForCommand (goTo)); });

        view.BuildContextMenu (items);

        for (const DxuiPopupMenuItem & item : items)
        {
            columns = (item.kind == DxuiPopupMenuItem::Kind::Submenu) ? &item : columns;
        }

        Assert::IsFalse  (items.empty());
        Assert::AreEqual (std::wstring (L"Show &text only"), items.front().command->label, L"The view's own choices come first");
        Assert::AreEqual (std::wstring (L"&Go to..."),       items.back().command->label,  L"and the host's items after them");
        Assert::IsNotNull (columns);
        Assert::AreEqual ((size_t) 6, columns->children.size(), L"Columns offers Auto, 1, 2, 4, 8 and 16");
    }


    TEST_METHOD (ContextMenu_AChoiceAppliesAndTellsTheHost)
    {
        CountingHexSource               source (256);
        DxuiHexView                     view;
        std::vector<DxuiPopupMenuItem>  items;
        int                             reports = 0;
        bool                            found   = false;


        view.SetSource (&source);
        view.SetOnSettingsChanged ([&reports]() { reports++; });
        view.BuildContextMenu (items);

        for (const DxuiPopupMenuItem & item : items)
        {
            if (!found && item.command != nullptr && item.command->label == L"&2-byte integer")
            {
                item.command->dispatch();
                found = true;
            }
        }

        Assert::IsTrue   (found);
        Assert::AreEqual (2, view.GetGrouping(), L"Choosing 2-byte integers groups the bytes in pairs");
        Assert::IsTrue   (view.IsShowingValues(), L"and shows values");
        Assert::AreEqual (1, reports, L"and the host hears of it once, to keep it");
    }


    TEST_METHOD (GoToOffset_PutsTheCaretThereAndScrollsToIt)
    {
        CountingHexSource  source (16 * 100);
        DxuiHexView        view;


        view.SetSource (&source);
        LayOut (view);

        view.GoToOffset (50 * 16);

        Assert::AreEqual (uint64_t (50 * 16), view.GetCaret(), L"The caret lands on the offset");
        Assert::AreEqual (uint64_t (1),       view.GetSelectionCount(), L"as a selection of one byte");
        Assert::IsTrue (view.GetTopRow() > 0, L"and the view scrolls until that row is on screen");

        view.GoToOffset (16 * 100);

        Assert::AreEqual (uint64_t (50 * 16), view.GetCaret(),
            L"An offset past the end is not a place to go");
    }


    TEST_METHOD (Tab_MovesBetweenTheColumnsThenLetsTheWalkGoOn)
    {
        CountingHexSource  source (256);
        DxuiHexView        view;


        view.SetSource (&source);
        LayOut (view);
        view.OnFocusEntered (true);

        Assert::IsTrue (view.GetActiveColumn() == DxuiHexView::Column::Hex,
            L"A forward walk into the view lands on the digits");

        Assert::IsTrue (view.OnKey (MakeKey (VK_TAB)),
            L"Tab is the view's while it has a column left to move to");
        Assert::IsTrue (view.GetActiveColumn() == DxuiHexView::Column::Text,
            L"and it moves to the characters");

        Assert::IsFalse (view.OnKey (MakeKey (VK_TAB)),
            L"A second Tab is declined, so the walk continues out of the view");
        Assert::IsTrue (view.GetActiveColumn() == DxuiHexView::Column::Text,
            L"leaving the column where the user left it");
    }


    TEST_METHOD (ShiftTab_RunsTheSameTwoStopsBackwards)
    {
        CountingHexSource  source (256);
        DxuiHexView        view;


        view.SetSource (&source);
        LayOut (view);
        view.OnFocusEntered (false);

        Assert::IsTrue (view.GetActiveColumn() == DxuiHexView::Column::Text,
            L"A backward walk into the view lands on the characters");

        Assert::IsTrue (view.OnKey (MakeKey (VK_TAB, true)),
            L"Shift+Tab moves back to the digits");
        Assert::IsTrue (view.GetActiveColumn() == DxuiHexView::Column::Hex,
            L"which is the first stop");

        Assert::IsFalse (view.OnKey (MakeKey (VK_TAB, true)),
            L"and a second Shift+Tab leaves the view for the control before it");
    }


    TEST_METHOD (Tab_LeavesCtrlTabToTheWindow)
    {
        CountingHexSource  source (256);
        DxuiHexView        view;
        DxuiKeyEvent       ev    = MakeKey (VK_TAB);


        view.SetSource (&source);
        LayOut (view);
        view.OnFocusEntered (true);

        ev.ctrl = true;

        Assert::IsFalse (view.OnKey (ev),
            L"Ctrl+Tab cycles a window's pages and is never the view's");
        Assert::IsTrue (view.GetActiveColumn() == DxuiHexView::Column::Hex,
            L"so the column is untouched by it");
    }


    TEST_METHOD (Selection_ReportsEveryChange)
    {
        CountingHexSource  source (256);
        DxuiHexView        view;
        int                changes = 0;


        view.SetSource (&source);
        LayOut (view);
        view.SetOnSelectionChanged ([&changes] () { changes++; });

        view.SelectByte (1, DxuiHexView::Column::Hex);
        view.ExtendSelectionTo (5);
        view.ClearSelection();
        view.ClearSelection();

        Assert::AreEqual (3, changes,
            L"Start, extend and loss are each reported, and clearing nothing is not a change");
    }


    //  A source that gives a byte a tip has it shown at once over that byte,
    //  in either column, anchored on the byte; none while a selection is
    //  dragged or a value is half typed, and none from a source without tips.
    TEST_METHOD (ByteTip_ComesFromTheSourceForTheByteUnderThePointer)
    {
        TipHexSource       source (256, 0x0400);
        CountingHexSource  plain  (256);
        DxuiHexView        view;
        RECT               hex    = {};
        RECT               text   = {};
        RECT               cell   = {};
        std::wstring       tip;



        view.SetSource (&source);
        LayOut (view);

        hex  = view.GetByteRect (0x12, DxuiHexView::Column::Hex);
        text = view.GetByteRect (0x12, DxuiHexView::Column::Text);

        Assert::IsTrue   (view.TryGetByteTipAt (POINT { hex.left + 1, hex.top + 1 }, cell, tip), L"over the hex column");
        Assert::AreEqual (std::wstring (L"$0412"), tip);
        Assert::IsTrue   (EqualRect (&cell, &hex) != FALSE, L"anchored on the byte");

        Assert::IsTrue   (view.TryGetByteTipAt (POINT { text.left + 1, text.top + 1 }, cell, tip), L"over the text column");
        Assert::AreEqual (std::wstring (L"$0412"), tip);
        Assert::IsTrue   (EqualRect (&cell, &text) != FALSE);

        Assert::IsFalse  (view.TryGetByteTipAt (POINT { 1, hex.top + 1 }, cell, tip), L"the offset column is no byte");

        (void) view.OnMouse (MakeMouse (DxuiMouseEventKind::Down, hex.left + 1, hex.top + 1));
        Assert::IsFalse  (view.TryGetByteTipAt (POINT { hex.left + 1, hex.top + 1 }, cell, tip), L"not while a selection is dragged");
        (void) view.OnMouse (MakeMouse (DxuiMouseEventKind::Up, hex.left + 1, hex.top + 1));
        Assert::IsTrue   (view.TryGetByteTipAt (POINT { hex.left + 1, hex.top + 1 }, cell, tip), L"and back once it ends");

        view.GetSourceEdit().SetEditable (true);
        view.SelectByte  (0x12, DxuiHexView::Column::Hex);
        (void) view.OnKey (DxuiKeyEvent { DxuiKeyEventKind::Char, L'4' });
        Assert::IsFalse  (view.TryGetByteTipAt (POINT { hex.left + 1, hex.top + 1 }, cell, tip), L"not while a value is half typed");

        view.SetSource (&plain);
        Assert::IsFalse  (view.TryGetByteTipAt (POINT { hex.left + 1, hex.top + 1 }, cell, tip), L"a source gives none unless it chooses to");
    }


    //  A view that fills a pane starts its address column at the pane's text
    //  inset in place of its padding, the bytes moving with it, and moves
    //  neither its first row nor its scrollbar. 106 DPI is where the inset in
    //  pixels is not the sum of its parts converted one at a time.
    TEST_METHOD (PaneTextInset_MovesTheAddressColumnNotTheTopOrTheScrollbar)
    {
        constexpr int       kDpis[]   = { 96, 106, 120, 144, 168 };
        constexpr LONG      kLeft     = 30;
        constexpr LONG      kTop      = 20;
        constexpr LONG      kWidth    = 800;
        constexpr LONG      kHeight   = 320;
        constexpr LONG      kBarSweep = 40;
        constexpr uint64_t  kBytes    = 0x1000;



        for (int dpi : kDpis)
        {
            CountingHexSource     source (kBytes);
            DxuiHexView           plain;
            DxuiHexView           inset;
            MockDxuiPainter       painter;
            MockDxuiTextRenderer  text;
            MockDxuiTheme         theme;
            DxuiDpiScaler         scaler;
            RECT                  plainAddress = {};
            RECT                  insetAddress = {};
            RECT                  plainByte    = {};
            RECT                  insetByte    = {};
            int                   textX        = 0;
            int                   overBar      = 0;
            std::wstring          at           = std::format (L"at {} DPI", dpi);



            scaler.SetDpi (dpi);
            textX = DxuiPaneMetrics::GetContentTextInsetPx (scaler);
            inset.SetPaneTextInset (true);

            for (DxuiHexView * view : { &plain, &inset })
            {
                view->SetSource      (&source);
                view->SetCellSizeDip (kCellW, kCellH);
                view->Layout         (RECT { kLeft, kTop, kLeft + kWidth, kTop + kHeight }, scaler);
            }

            inset.Paint (painter, text, theme);

            plainAddress = plain.GetRowOffsetRect (0);
            insetAddress = inset.GetRowOffsetRect (0);
            plainByte    = plain.GetByteRect (0, DxuiHexView::Column::Hex);
            insetByte    = inset.GetByteRect (0, DxuiHexView::Column::Hex);

            Assert::AreEqual (kLeft,                          plainAddress.left, (L"without it, the addresses start at the padding " + at).c_str());
            Assert::AreEqual (kLeft + textX,                  insetAddress.left, (L"with it, at the pane's text inset " + at).c_str());
            Assert::IsTrue   (std::ranges::any_of (text.Calls(), [&] (const RecordedTextCall & call) { return call.text == L"0000" && call.x == (float) (kLeft + textX); }),
                              (L"where the first address is drawn " + at).c_str());
            Assert::AreEqual (plainByte.left + textX,         insetByte.left,    (L"the bytes move with them " + at).c_str());
            Assert::AreEqual (plainAddress.top,               insetAddress.top,  (L"the first row is where it was " + at).c_str());

            Assert::IsTrue (inset.IsScrollbarVisible(), at.c_str());

            for (LONG x = kLeft + kWidth - kBarSweep; x < kLeft + kWidth; x++)
            {
                POINT  pt = { x, kTop + kHeight / 2 };

                Assert::AreEqual (plain.IsOverScrollbar (pt), inset.IsOverScrollbar (pt), (L"the scrollbar is where it was " + at).c_str());
                overBar += inset.IsOverScrollbar (pt) ? 1 : 0;
            }

            Assert::IsTrue (overBar > 0, (L"and the sweep crossed it " + at).c_str());
        }
    }
};