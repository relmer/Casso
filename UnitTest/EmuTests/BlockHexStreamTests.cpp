#include "Pch.h"
#include "Ui/DiskInspector/BoxedHexStream.h"
#include "Ui/DiskInspector/HexPairLayout.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHexStreamTests
//
//  The block inspector's hex views without a window: a volume's blocks as
//  one stream of boxes, and where A's and B's views go while comparing.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockHexStreamTests)
{
public:

    static constexpr uint32_t  kBoxes     = 4;
    static constexpr uint32_t  kBoxBytes  = 512;


    TEST_METHOD (Stream_EachOffsetIsInTheBoxThatStartsAtOrBeforeIt)
    {
        BoxedHexStream  stream;



        stream.SetLayout (kBoxes, kBoxBytes);

        Assert::AreEqual ((uint64_t) kBoxes * kBoxBytes, stream.GetByteCount());
        Assert::AreEqual ((uint32_t) 0, stream.GetBoxAt (0));
        Assert::AreEqual ((uint32_t) 1, stream.GetBoxAt (kBoxBytes));
        Assert::AreEqual ((uint32_t) 2, stream.GetBoxAt (3 * kBoxBytes - 1));
        Assert::AreEqual ((uint64_t) 3 * kBoxBytes, stream.GetBoxStart (3));
    }


    TEST_METHOD (Stream_OnlyABoxCopiedInIsRead)
    {
        BoxedHexStream   stream;
        vector<Byte>     bytes (kBoxBytes, 0xA5);
        vector<uint8_t>  out   (4, 0);



        stream.SetLayout (kBoxes, kBoxBytes);
        Assert::IsTrue (stream.IsByteAbsent (kBoxBytes + 3), L"no box is read before it is copied in");

        stream.SetBox (1, bytes, {});

        Assert::IsTrue  (stream.HasBox (1));
        Assert::IsFalse (stream.IsByteAbsent (kBoxBytes + 3));
        Assert::IsTrue  (stream.IsByteAbsent (2 * kBoxBytes), L"the next box is absent");

        stream.ReadBytes (kBoxBytes + 3, out);
        Assert::AreEqual ((uint8_t) 0xA5, out[0]);

        stream.ClearBoxes();
        Assert::IsFalse (stream.HasBox (1));
    }


    TEST_METHOD (Stream_EachBoxStartsARowWhateverTheBytesAcross)
    {
        constexpr uint32_t  kRowBytes = 22;     // 24 rows of 22 bytes hold a 512-byte box
        constexpr uint32_t  kSlot     = 528;

        BoxedHexStream   stream;
        vector<Byte>     bytes (kBoxBytes, 0xA5);
        vector<uint8_t>  out   (1, 0);
        std::wstring     label;
        uint32_t         box   = 0;
        uint32_t         at    = 0;



        stream.SetLayout   (kBoxes, kBoxBytes);
        stream.SetBox      (1, bytes, {});
        stream.SetRowBytes (kRowBytes);

        Assert::AreEqual (kSlot, stream.GetSlotBytes());
        Assert::AreEqual ((uint64_t) kSlot, stream.GetBoxStart (1), L"box 1 starts the row after box 0's last");
        Assert::AreEqual ((uint64_t) kBoxes * kSlot, stream.GetByteCount());
        Assert::IsTrue   (stream.HasBox (1), L"a new row width keeps the boxes copied in");

        Assert::IsTrue   (stream.TryGetBoxOffset (kSlot + 7, box, at));
        Assert::AreEqual (1u, box);
        Assert::AreEqual (7u, at);
        Assert::IsFalse  (stream.TryGetBoxOffset (kSlot + kBoxBytes, box, at), L"a byte past the box's last is no byte of it");
        Assert::IsTrue   (stream.IsByteAbsent (kSlot + kBoxBytes), L"and is drawn as absent");

        stream.ReadBytes (kSlot + 7, out);
        Assert::AreEqual ((uint8_t) 0xA5, out[0]);

        Assert::IsTrue   (stream.TryGetRowLabel (kSlot + kRowBytes, label));
        Assert::AreEqual (std::wstring (L"016"), label, L"the box's second row is at 0x16 in it");
    }


    TEST_METHOD (Stream_ARegionIdFindsItsBox)
    {
        BoxedHexStream     stream;
        vector<uint16_t>   regions (1, 0);



        stream.SetLayout (kBoxes, kBoxBytes);
        stream.ReadRegions (2 * kBoxBytes, regions);

        Assert::AreEqual (BoxedHexStream::ToRegion (2), regions[0]);
        Assert::AreEqual ((uint32_t) 2, stream.FindBox (regions[0]));
        Assert::AreNotEqual (BoxedHexStream::ToRegion (1), BoxedHexStream::ToRegion (2));
    }


    TEST_METHOD (Pair_OneImageFillsTheArea)
    {
        DxuiDpiScaler           scaler;
        HexPairLayout::Inputs   in;
        HexPairLayout::Frames   f;



        in.area      = { 0, 0, 800, 600 };
        in.pickBytes = [&] (float widthPx) { return HexPairLayout::FitBytesPerRow (scaler, widthPx, 32); };
        f            = HexPairLayout::Place (in, scaler);

        Assert::IsTrue (EqualRect (&f.a, &in.area) != FALSE);
        Assert::IsTrue (IsRectEmpty (&f.b) != FALSE);
    }


    TEST_METHOD (Pair_StackedPutsBUnderAAndSideBySidePutsItBeside)
    {
        DxuiDpiScaler           scaler;
        HexPairLayout::Inputs   in;
        HexPairLayout::Frames   f;



        in.area      = { 0, 0, 1600, 900 };
        in.isPair    = true;
        in.pickBytes = [&] (float widthPx) { return HexPairLayout::FitBytesPerRow (scaler, widthPx, 32); };

        in.arrangement = HexPairLayout::Arrangement::Stacked;
        f              = HexPairLayout::Place (in, scaler);

        Assert::IsFalse (f.isSide);
        Assert::IsTrue  (f.a.bottom <= f.titleB.top && f.titleB.bottom <= f.b.top);

        in.arrangement = HexPairLayout::Arrangement::SideBySide;
        f              = HexPairLayout::Place (in, scaler);

        Assert::IsTrue (f.isSide);
        Assert::IsTrue (f.a.right <= f.b.left);
        Assert::AreEqual (f.a.top, f.b.top);
    }


    //  Automatic arrangement for an area `widthPx` wide and `heightPx` tall,
    //  with as many bytes across each view as fit, up to a block.
    static HexPairLayout::Frames PlaceAuto (int widthPx, int heightPx)
    {
        DxuiDpiScaler          scaler;
        HexPairLayout::Inputs  in;



        in.area      = { 0, 0, widthPx, heightPx };
        in.isPair    = true;
        in.unitBytes = 512;
        in.pickBytes = [scaler] (float eachPx) { return HexPairLayout::FitBytesPerRow (scaler, eachPx, 512); };

        return HexPairLayout::Place (in, scaler);
    }


    TEST_METHOD (Pair_AutoPutsTheViewsSideBySideWhenEachFitsEightBytes)
    {
        DxuiDpiScaler          scaler;
        HexPairLayout::Frames  f;



        //  The block inspector's hex area in a maximized window.
        for (int height : { 400, 900, 1600 })
        {
            f = PlaceAuto (840, height);

            Assert::IsTrue (f.isSide, L"an 840 px area puts the views side by side, whatever its height");
            Assert::IsTrue (HexPairLayout::FitBytesPerRow (scaler, (float) (f.a.right - f.a.left), 512) >= HexPairLayout::kMinSidePerRow, L"with at least 8 bytes across each");
        }

        //  The narrowest area with 8 bytes across each view side by side.
        f = PlaceAuto (2 * HexPairLayout::GetViewWidthPx (scaler, HexPairLayout::kMinSidePerRow) + scaler.ToPx ((int) HexPairLayout::kViewGapDip), 900);
        Assert::IsTrue (f.isSide, L"8 bytes across each view is enough");
    }


    TEST_METHOD (Pair_AutoStacksTheViewsWhenEachFitsFewerThanEightBytes)
    {
        DxuiDpiScaler          scaler;
        HexPairLayout::Frames  f;



        f = PlaceAuto (2 * HexPairLayout::GetViewWidthPx (scaler, HexPairLayout::kMinSidePerRow - 1) + scaler.ToPx ((int) HexPairLayout::kViewGapDip), 1600);

        Assert::IsFalse  (f.isSide, L"7 bytes across each view stacks them");
        Assert::AreEqual (f.a.right - f.a.left, f.b.right - f.b.left, L"each as wide as the area");
    }


    TEST_METHOD (Pair_TheFittedBytesPerRowFitTheWidth)
    {
        DxuiDpiScaler  scaler;



        for (int width = 200; width <= 1400; width += 150)
        {
            int  bytes = HexPairLayout::FitBytesPerRow (scaler, (float) width, 32);

            Assert::IsTrue (bytes >= 1 && bytes <= 32);

            if (bytes > 1)
            {
                Assert::IsTrue (HexPairLayout::GetViewWidthPx (scaler, bytes) <= width);
            }
        }
    }
};
