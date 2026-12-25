#include "Pch.h"

#include "MockDxuiPainter.h"
#include "MockDxuiTextRenderer.h"
#include "MockDxuiTheme.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace DxuiImageStripMarkTests
{
    static constexpr float     kAspect     = 560.0f / 384.0f;
    static constexpr float     kLabelRoom  = 20.0f;
    static constexpr RECT      kStripRect  = { 0, 0, 600, 82 };
    static constexpr wchar_t   kResetGlyph = L'\xE72C';
    static constexpr wchar_t   kForkGlyph  = L'\xE8B1';
    static constexpr uint64_t  kForkMark   = 4500;





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  MarkingSource
    //
    //  A strip source with no pictures and the marks a test gives it.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class MarkingSource : public IDxuiImageStripSource
    {
    public:
        void   SetCellLayout   (int count, SIZE cellPx) override { cells = count; size = cellPx; }
        Image  GetCellImage    (int index) override              { (void) index; return nullptr; }
        Image  GetPreviewImage (int index) override              { (void) index; return nullptr; }
        void   OnCellClicked   (int index) override              { (void) index; }

        void   GetMarks (std::vector<DxuiStripMark> & outMarks) override { outMarks = marks; }

        void   GetForkRows (uint64_t markId, std::vector<DxuiStripForkRow> & outRows) override
        {
            outRows = (markId == forkMark) ? rows : std::vector<DxuiStripForkRow>();
        }

        void   OnForkRowHovered (uint64_t rowId) override { hovered = rowId; hovers++; }
        void   OnForkRowClicked (uint64_t rowId) override { clicked = rowId; }

        static DxuiStripMark  MakeMark (float offset, wchar_t glyph, const wchar_t * tip, int count = 1)
        {
            DxuiStripMark  mark;



            mark.offset = offset;
            mark.glyph  = glyph;
            mark.tip    = tip;
            mark.count  = count;
            return mark;
        }

        int                             cells    = 0;
        SIZE                            size     = {};
        std::vector<DxuiStripMark>      marks;
        std::vector<DxuiStripForkRow>   rows;
        uint64_t                        forkMark = 0;
        uint64_t                        hovered  = 0;
        uint64_t                        clicked  = 0;
        int                             hovers   = 0;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  StripRig
    //
    //  A strip lying down, laid out at 96 DPI over a marking source.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class StripRig
    {
    public:
        DxuiImageStrip        strip;
        MarkingSource         source;
        MockDxuiTextRenderer  text;
        MockDxuiPainter       painter;
        MockDxuiTheme         theme;
        DxuiDpiScaler         scaler;



        StripRig()
        {
            strip.SetSource       (&source);
            strip.SetAspect       (kAspect);
            strip.SetTextRenderer (&text);
            strip.SetLabelRoomDp  (kLabelRoom);
            strip.Layout          (kStripRect, true, scaler);
        }



        void Paint()
        {
            strip.Paint (painter, text, theme, false, false, true);
        }



        int CountStrings (const std::wstring & label) const
        {
            int  count = 0;



            for (const RecordedTextCall & call : text.Calls())
            {
                count += (call.kind == RecordedTextKind::DrawString && call.text == label) ? 1 : 0;
            }

            return count;
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  DxuiImageStripMarkTests
    //
    //  The marks a source gives a strip: each a line and a glyph badge at its
    //  offset, a count beside a glyph above 1, marks too close to tell apart
    //  merged into one badge, and each badge's tip.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (DxuiImageStripMarkTests)
    {
    public:

        TEST_METHOD (MarksPaintAtTheirOffsetsWithAGlyphBadge)
        {
            StripRig  rig;
            RECT      pictures = {};



            rig.source.marks = { MarkingSource::MakeMark (1.0f, kResetGlyph, L"Reset"), MarkingSource::MakeMark (3.5f, kResetGlyph, L"Reset") };
            rig.Paint();

            pictures = rig.strip.GetPicturesRect();

            Assert::AreEqual<size_t> (2, rig.strip.GetMarkBadges().size(), L"a badge for each mark");
            Assert::AreEqual (rig.strip.GetLineAlong (1.0f), rig.strip.GetMarkBadges()[0].along, L"the first at its offset");
            Assert::AreEqual (rig.strip.GetLineAlong (3.5f), rig.strip.GetMarkBadges()[1].along, L"the second at its offset");
            Assert::AreEqual (pictures.bottom, rig.strip.GetMarkBadges()[0].rect.bottom, L"on the pictures' bottom edge");
            Assert::AreEqual (2, rig.CountStrings (std::wstring (1, kResetGlyph)), L"each with its glyph");
        }


        TEST_METHOD (AMarkWithACountDrawsItBesideTheGlyph)
        {
            StripRig  rig;
            RECT      single = {};
            RECT      wide   = {};



            rig.source.marks = { MarkingSource::MakeMark (1.0f, kResetGlyph, L"Reset"), MarkingSource::MakeMark (4.0f, kForkGlyph, L"Fork", 3) };
            rig.Paint();

            Assert::AreEqual<size_t> (2, rig.strip.GetMarkBadges().size(), L"a badge for each mark");

            single = rig.strip.GetMarkBadges()[0].rect;
            wide   = rig.strip.GetMarkBadges()[1].rect;

            Assert::AreEqual (1, rig.CountStrings (std::wstring (1, kForkGlyph) + L"3"), L"the count beside the glyph");
            Assert::IsTrue   (wide.right - wide.left > single.right - single.left, L"in a wider badge");
        }


        TEST_METHOD (ABranchMarkDrawsItsBranchWithTheCountBesideIt)
        {
            StripRig       rig;
            DxuiStripMark  branch = MarkingSource::MakeMark (4.0f, 0, L"Other branches", 3);
            RECT           badge  = {};
            int            drawn  = 0;



            branch.art       = DxuiStripMarkArt::Branch;
            rig.source.marks = { branch };
            rig.Paint();

            badge = rig.strip.GetMarkBadges().front().rect;

            for (const RecordedTextCall & call : rig.text.IconCalls())
            {
                bool  isSquare  = call.width == call.height && call.width > 1.0f && call.width < (float) (badge.bottom - badge.top);
                bool  isInFirst = call.x >= (float) badge.left && call.x + call.width <= (float) (badge.left + badge.bottom - badge.top) + 0.5f;



                drawn += (isSquare && isInFirst) ? 1 : 0;
            }

            Assert::AreEqual (1, drawn, L"the branch, drawn as a picture in the badge's first square");
            Assert::AreEqual (1, rig.CountStrings (L"3"), L"the count beside it, with no glyph");
        }


        TEST_METHOD (TheBranchArtCoversBothLinesAndLeavesTheRestClear)
        {
            constexpr int          kSize  = 20;
            std::vector<uint32_t>  pixels;
            auto                   alphaAt = [&] (int x, int y) { return pixels[(size_t) y * kSize + (size_t) x] >> 24; };



            DxuiBranchArt::Draw (kSize, 0xFFFFFFFFu, pixels);

            Assert::AreEqual<size_t> (kSize * kSize, pixels.size());
            Assert::IsTrue (alphaAt (1,  15) > 128, L"the main line at the left edge");
            Assert::IsTrue (alphaAt (18, 15) > 128, L"the main line at the right edge");
            Assert::IsTrue (alphaAt (18, 4)  > 128, L"the branch at the right edge, above it");
            Assert::AreEqual (0u, alphaAt (1,  1),  L"clear above the main line at the left");
            Assert::AreEqual (0u, alphaAt (18, 10), L"clear between the lines at the right");
            Assert::AreEqual (0u, alphaAt (10, 19), L"clear below the main line");
            Assert::AreEqual ((pixels[15 * kSize + 1] >> 16) & 0xFFu, alphaAt (1, 15), L"premultiplied by its coverage");
        }


        TEST_METHOD (MarksTooCloseToTellApartShareABadge)
        {
            StripRig  rig;



            rig.source.marks = { MarkingSource::MakeMark (2.0f, kResetGlyph, L"Reset"), MarkingSource::MakeMark (2.01f, kResetGlyph, L"Power cycle") };
            rig.Paint();

            Assert::AreEqual<size_t> (1, rig.strip.GetMarkBadges().size(), L"one badge");
            Assert::AreEqual (std::wstring (L"Reset\nPower cycle"), rig.strip.GetMarkBadges().front().tip, L"whose tip lists both");
        }


        TEST_METHOD (AResetJoiningItsForkIsDrawnAsTheFork)
        {
            StripRig       rig;
            DxuiStripMark  fork = MarkingSource::MakeMark (2.01f, 0, L"Other branches");



            fork.art         = DxuiStripMarkArt::Branch;
            fork.hasRows     = true;
            fork.id          = kForkMark;
            rig.source.marks = { MarkingSource::MakeMark (2.0f, kResetGlyph, L"Reset"), fork };
            rig.Paint();

            Assert::AreEqual<size_t>   (1, rig.strip.GetMarkBadges().size(), L"one badge");
            Assert::IsTrue             (rig.strip.GetMarkBadges().front().hasRows, L"with the fork's rows");
            Assert::AreEqual<uint64_t> (kForkMark, rig.strip.GetMarkBadges().front().id, L"keyed by the fork");
            Assert::AreEqual           (rig.strip.GetLineAlong (2.0f), rig.strip.GetMarkBadges().front().along, L"at the first mark's offset");
            Assert::AreEqual           (0, rig.CountStrings (std::wstring (1, kResetGlyph)), L"drawn as the branch, not the reset's glyph");
        }


        TEST_METHOD (ABadgeHasItsTip)
        {
            StripRig         rig;
            RECT             badge  = {};
            RECT             anchor = {};
            const wchar_t  * tip    = nullptr;



            rig.source.marks = { MarkingSource::MakeMark (2.0f, kResetGlyph, L"Reset at 10:15:03") };
            rig.Paint();

            Assert::AreEqual<size_t> (1, rig.strip.GetMarkBadges().size(), L"a badge for the mark");

            badge = rig.strip.GetMarkBadges()[0].rect;
            tip   = rig.strip.GetTooltipAt ((badge.left + badge.right) / 2, (badge.top + badge.bottom) / 2, anchor);

            Assert::IsNotNull (tip, L"the badge has a tip");
            Assert::AreEqual  (std::wstring (L"Reset at 10:15:03"), std::wstring (tip));
            Assert::IsTrue    (EqualRect (&anchor, &badge) != FALSE, L"anchored on the badge");
        }


        //  Two rows for the fork mark kForkMark.
        static void AddForkRows (MarkingSource & source)
        {
            DxuiStripForkRow  row;



            source.forkMark = kForkMark;

            row.id     = 11;
            row.ranFor = L"Ran 0:05 past the fork";
            row.leftAt = L"Left at 10:15:03 PM";
            source.rows.push_back (row);

            row.id = 12;
            source.rows.push_back (row);
        }


        TEST_METHOD (AFlyoutOpensAfterTheDelayWithARowPerBranch)
        {
            MarkingSource    source;
            DxuiStripFlyout  flyout;



            AddForkRows (source);

            flyout.Track (&source, true, kForkMark, RECT {}, 0);
            flyout.Sync  (DxuiStripFlyout::kOpenDelayMs - 1);

            Assert::IsFalse (flyout.IsOpen(), L"not before the delay");

            flyout.Sync (DxuiStripFlyout::kOpenDelayMs);

            Assert::IsTrue           (flyout.IsOpen(), L"open once the pointer has rested");
            Assert::AreEqual<size_t> (2, flyout.GetRows().size(), L"a row per branch");
        }


#ifdef _DEBUG
        //  Each open takes a popup from the host's pool, and each close
        //  returns it, so opening the flyout again and again does not grow
        //  the pool.
        TEST_METHOD (AClosedFlyoutReturnsItsPopupToThePool)
        {
            MarkingSource    source;
            DxuiStripFlyout  flyout;
            DxuiHwndSource   host (RECT { 0, 0, 1024, 768 }, 6.0f, std::make_unique<DxuiPanel>());
            int64_t          nowMs = 0;



            DxuiResetUiThreadIdForTest();
            AddForkRows (source);

            flyout.SetPopupHost (&host);

            for (int i = 0; i < 4; i++)
            {
                flyout.Track (&source, true, kForkMark, RECT {}, nowMs);
                flyout.Sync  (nowMs + DxuiStripFlyout::kOpenDelayMs);
                flyout.Track (&source, false, 0, RECT {}, nowMs + DxuiStripFlyout::kOpenDelayMs);

                nowMs += 2 * DxuiStripFlyout::kOpenDelayMs;

                Assert::AreEqual<size_t> (0, host.GetPopupActiveCount(), L"no popup still checked out");
            }

            Assert::IsTrue (host.GetPopupMisses() == 0, L"the pool never grew");
        }
#endif


        TEST_METHOD (AHoverGoesToTheSourceAndAClickSwitchesAndCloses)
        {
            MarkingSource    source;
            DxuiStripFlyout  flyout;
            int              rowPx = (int) (DxuiStripFlyout::kPictureDip + 2.0f * DxuiStripFlyout::kPadDip);



            AddForkRows (source);

            flyout.Track (&source, true, kForkMark, RECT {}, 0);
            flyout.Sync  (DxuiStripFlyout::kOpenDelayMs);

            flyout.HoverAt (POINT { 10, rowPx + 1 });

            Assert::AreEqual<uint64_t> (12, source.hovered, L"the second row is hovered");

            flyout.ClickAt (POINT { 10, rowPx + 1 });

            Assert::AreEqual<uint64_t> (12, source.clicked, L"a click goes to the source");
            Assert::AreEqual<uint64_t> (0,  source.hovered, L"and the hover ends");
            Assert::IsFalse            (flyout.IsOpen(), L"the flyout closes");
        }


        //  The preview is of the row under the pointer, so it changes with
        //  the rows while the pointer rests.
        TEST_METHOD (AHoveredRowThatChangesGoesToTheSourceAgain)
        {
            MarkingSource    source;
            DxuiStripFlyout  flyout;
            int64_t          nowMs = DxuiStripFlyout::kOpenDelayMs;



            AddForkRows (source);

            flyout.Track (&source, true, kForkMark, RECT {}, 0);
            flyout.Sync  (nowMs);

            flyout.HoverAt (POINT { 10, 1 });
            Assert::AreEqual<uint64_t> (11, source.hovered, L"the first row is hovered");

            source.rows.erase (source.rows.begin());
            flyout.Sync (nowMs);

            Assert::AreEqual<uint64_t> (12, source.hovered, L"the row that moved under the pointer");

            source.rows.front().id = 13;
            flyout.Sync (nowMs);

            Assert::AreEqual<uint64_t> (13, source.hovered, L"and the one that took its place");
        }


        TEST_METHOD (AHoveredRowThatIsGoneEndsTheHover)
        {
            MarkingSource    source;
            DxuiStripFlyout  flyout;
            int64_t          nowMs = DxuiStripFlyout::kOpenDelayMs;
            int              rowPx = (int) (DxuiStripFlyout::kPictureDip + 2.0f * DxuiStripFlyout::kPadDip);



            AddForkRows (source);

            flyout.Track (&source, true, kForkMark, RECT {}, 0);
            flyout.Sync  (nowMs);

            flyout.HoverAt (POINT { 10, rowPx + 1 });
            Assert::AreEqual<uint64_t> (12, source.hovered, L"the second row is hovered");

            source.rows.pop_back();
            flyout.Sync (nowMs);

            Assert::AreEqual<uint64_t> (0,  source.hovered,         L"no row is under the pointer");
            Assert::AreEqual           (-1, flyout.GetHoveredRow(), L"and none is highlighted");
        }


        TEST_METHOD (MovingOffTheMarkClosesTheFlyout)
        {
            MarkingSource    source;
            DxuiStripFlyout  flyout;



            AddForkRows (source);

            flyout.Track (&source, true, kForkMark, RECT {}, 0);
            flyout.Sync  (DxuiStripFlyout::kOpenDelayMs);
            flyout.Track (&source, false, 0, RECT {}, DxuiStripFlyout::kOpenDelayMs);

            Assert::IsFalse (flyout.IsOpen(), L"closed");
        }


        //  A source can close the flyout again from the call that ends the
        //  hover, as one that switches branches does. The flyout is closed by
        //  then, so the second close does nothing.
        TEST_METHOD (ACloseInsideACloseDoesNothing)
        {
            class ClosingSource : public MarkingSource
            {
            public:
                void OnForkRowHovered (uint64_t rowId) override
                {
                    constexpr int  kMostEnds = 3;



                    if (rowId == 0 && ends < kMostEnds)
                    {
                        ends++;
                        wasOpen = wasOpen || flyout->IsOpen();
                        flyout->Close();
                    }
                }

                DxuiStripFlyout  * flyout  = nullptr;
                int                ends    = 0;
                bool               wasOpen = false;
            };

            ClosingSource    source;
            DxuiStripFlyout  flyout;



            AddForkRows (source);
            source.flyout = &flyout;

            flyout.Track   (&source, true, kForkMark, RECT {}, 0);
            flyout.Sync    (DxuiStripFlyout::kOpenDelayMs);
            flyout.HoverAt (POINT { 10, 1 });
            flyout.Close   ();

            Assert::AreEqual (1, source.ends, L"the hover ends once");
            Assert::IsFalse  (source.wasOpen, L"with the flyout closed already");
        }


        //  The source can be gone by the time the strip is destroyed.
        TEST_METHOD (AFlyoutDestroyedWhileOpenDoesNotCallItsSource)
        {
            MarkingSource                     source;
            std::unique_ptr<DxuiStripFlyout>  flyout = std::make_unique<DxuiStripFlyout>();
            int                               hovers = 0;



            AddForkRows (source);

            flyout->Track   (&source, true, kForkMark, RECT {}, 0);
            flyout->Sync    (DxuiStripFlyout::kOpenDelayMs);
            flyout->HoverAt (POINT { 10, 1 });

            hovers = source.hovers;
            flyout.reset();

            Assert::AreEqual (hovers, source.hovers, L"no call from the destructor");
        }


        //  A strip whose source is removed closes its flyout first, while the
        //  source is there to take the end of the hover.
        TEST_METHOD (RemovingTheSourceClosesTheFlyout)
        {
            StripRig       rig;
            DxuiStripMark  mark  = MarkingSource::MakeMark (2.0f, kForkGlyph, L"Other branches");
            RECT           badge = {};



            AddForkRows (rig.source);

            mark.hasRows     = true;
            mark.id          = kForkMark;
            rig.source.marks = { mark };
            rig.Paint();

            badge = rig.strip.GetMarkBadges()[0].rect;

            (void) rig.strip.OnMouseMove ((badge.left + badge.right) / 2, (badge.top + badge.bottom) / 2);

            rig.strip.GetFlyout().Sync    ((int64_t) GetTickCount64() + DxuiStripFlyout::kOpenDelayMs);
            rig.strip.GetFlyout().HoverAt (POINT { 10, 1 });
            Assert::AreEqual<uint64_t> (11, rig.source.hovered, L"the first row is hovered");

            rig.strip.SetSource (nullptr);

            Assert::IsFalse            (rig.strip.GetFlyout().IsOpen(), L"the flyout is closed");
            Assert::AreEqual<uint64_t> (0, rig.source.hovered, L"and the hover ended");
        }


        TEST_METHOD (RowsAreHitByHeight)
        {
            Assert::AreEqual (0,  DxuiStripFlyout::HitTestRow (0,   76, 2), L"the first row's top");
            Assert::AreEqual (1,  DxuiStripFlyout::HitTestRow (76,  76, 2), L"the second row's top");
            Assert::AreEqual (-1, DxuiStripFlyout::HitTestRow (152, 76, 2), L"below the rows");
            Assert::AreEqual (-1, DxuiStripFlyout::HitTestRow (-1,  76, 2), L"above them");
        }


        TEST_METHOD (AMarkWithRowsHasNoTip)
        {
            StripRig       rig;
            RECT           anchor = {};
            DxuiStripMark  mark   = MarkingSource::MakeMark (2.0f, kForkGlyph, L"Other branches");
            RECT           badge  = {};



            mark.hasRows     = true;
            rig.source.marks = { mark };
            rig.Paint();

            Assert::AreEqual<size_t> (1, rig.strip.GetMarkBadges().size(), L"a badge for the mark");

            badge = rig.strip.GetMarkBadges()[0].rect;

            Assert::IsNull (rig.strip.GetTooltipAt ((badge.left + badge.right) / 2, (badge.top + badge.bottom) / 2, anchor), L"its flyout opens in place of a tip");
        }


        TEST_METHOD (ASourceWithNoMarksPaintsNone)
        {
            StripRig  rig;



            rig.Paint();

            Assert::IsTrue (rig.strip.GetMarkBadges().empty(), L"no badges");
        }
    };
}
