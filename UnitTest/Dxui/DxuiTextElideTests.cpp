#include "Pch.h"

#include "../EhmTestHelper.h"
#include "MockDxuiTextRenderer.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextElideTests
//
//  Fitting text to a WIDTH rather than to a character count.
//
//  The mock renderer measures a flat 7 DIP per character, which is what makes
//  these deterministic -- the point of the class is that the real answer comes
//  from the renderer, and the tests exercise the search rather than any
//  particular font's metrics.
//
//  The two modes sacrifice opposite ends and both are covered, because which
//  end carries the meaning depends entirely on what the string is: the first
//  words identify a label, the last components identify a path.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DxuiTextElideTests)
{
public:

    static constexpr float  kGlyph = 7.0f;      // the mock's per-character width
    static constexpr float  kFont  = 13.0f;

    std::wstring Elide (MockDxuiTextRenderer & r, const wchar_t * s, float maxWidth, DxuiElide mode)
    {
        return DxuiTextElide::ToWidth (r, s, kFont, L"Segoe UI", maxWidth, mode);
    }


    TEST_METHOD (TextThatFitsIsUntouched)
    {
        MockDxuiTextRenderer   r;

        Assert::AreEqual (std::wstring (L"short"), Elide (r, L"short", 100.0f, DxuiElide::Tail));
        Assert::AreEqual (std::wstring (L"short"), Elide (r, L"short", 100.0f, DxuiElide::PathHead));
    }


    TEST_METHOD (ElideNoneNeverTrimsEvenWhenItOverflows)
    {
        MockDxuiTextRenderer   r;

        Assert::AreEqual (std::wstring (L"a string far too wide for this box"),
                          Elide (r, L"a string far too wide for this box", 20.0f, DxuiElide::None));
    }


    //
    //  Tail: keep the beginning, for labels.
    //

    TEST_METHOD (TailKeepsTheStartAndFitsTheBudget)
    {
        MockDxuiTextRenderer   r;
        std::wstring           out = Elide (r, L"An extremely long button label", 70.0f, DxuiElide::Tail);

        Assert::IsTrue (out.rfind (L"An", 0) == 0, L"the start survives");
        Assert::IsTrue (out.back() == L'\x2026', L"it ends with an ellipsis");
        Assert::IsTrue ((float) out.length() * kGlyph <= 70.0f, L"and it fits");
    }


    // A box too small for even one character plus the ellipsis still has to
    // say "there is more here"; an empty cell says the value is unset.
    TEST_METHOD (TailFallsBackToABareEllipsis)
    {
        MockDxuiTextRenderer   r;

        Assert::AreEqual (std::wstring (L"\x2026"), Elide (r, L"anything", 7.0f, DxuiElide::Tail));
    }


    //
    //  PathHead: keep the end, for paths.
    //

    TEST_METHOD (PathHeadKeepsTheLeafAndDropsTheHead)
    {
        MockDxuiTextRenderer   r;
        std::wstring           out = Elide (r, L"C:\\Users\\somebody\\Pictures\\Casso Screenshots",
                                            140.0f, DxuiElide::PathHead);

        Assert::IsTrue (out.rfind (L"\x2026", 0) == 0, L"it leads with an ellipsis");
        Assert::IsTrue (out.find (L"Casso Screenshots") != std::wstring::npos, L"the leaf survives");
        Assert::IsTrue (out.find (L"somebody") == std::wstring::npos, L"the head is dropped");
        Assert::IsTrue ((float) out.length() * kGlyph <= 140.0f, L"and it fits");
    }


    // A component sliced in half looks like a real folder and is not, so the
    // cut lands on a separator.
    TEST_METHOD (PathHeadCutsOnASeparator)
    {
        MockDxuiTextRenderer   r;
        std::wstring           out = Elide (r, L"C:\\Users\\somebody\\Pictures\\Casso Screenshots",
                                            140.0f, DxuiElide::PathHead);

        Assert::IsTrue (out.length() > 1);
        Assert::AreEqual (L'\\', out[1], L"the character after the ellipsis is a separator");
    }


    // Snapping to a separator only ever shortens, so a wider box must not
    // produce a longer result than the box allows.
    TEST_METHOD (PathHeadHonorsTheBudgetAtSeveralWidths)
    {
        MockDxuiTextRenderer   r;
        float                  widths[] = { 60.0f, 100.0f, 140.0f, 200.0f };
        size_t                 i        = 0;

        for (i = 0; i < std::size (widths); i++)
        {
            std::wstring   out = Elide (r, L"C:\\Users\\somebody\\Pictures\\Casso Screenshots",
                                        widths[i], DxuiElide::PathHead);

            Assert::IsTrue ((float) out.length() * kGlyph <= widths[i],
                            L"every width produces something that fits");
        }
    }


    // A path with no separator left to cut on still has to come back within
    // budget rather than overflow the row.
    TEST_METHOD (PathHeadWithNoSeparatorStillFits)
    {
        MockDxuiTextRenderer   r;
        std::wstring           out = Elide (r, L"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", 70.0f,
                                            DxuiElide::PathHead);

        Assert::IsTrue ((float) out.length() * kGlyph <= 70.0f);
        Assert::IsTrue (out.rfind (L"\x2026", 0) == 0);
    }


    //
    //  Middle: keep both ends, for a device description, and never cut the
    //  kept suffix.
    //

    std::wstring ElideMiddle (MockDxuiTextRenderer & r, const wchar_t * s, float maxWidth, size_t keptSuffix)
    {
        return DxuiTextElide::ToWidth (r, s, kFont, L"Segoe UI", maxWidth, DxuiElide::Middle, keptSuffix);
    }


    TEST_METHOD (MiddleLeavesAFittingStringUnchanged)
    {
        MockDxuiTextRenderer   r;

        Assert::AreEqual (std::wstring (L"Pad +1"), ElideMiddle (r, L"Pad +1", 100.0f, 3));
        Assert::AreEqual (std::wstring (L"Pad"),    ElideMiddle (r, L"Pad",    100.0f, 0));
    }


    // Fifteen characters' room: seven of the head, the ellipsis, seven of
    // the tail.
    TEST_METHOD (MiddleKeepsTheHeadAndTheTailWithOneEllipsisBetween)
    {
        MockDxuiTextRenderer   r;
        std::wstring           out = ElideMiddle (r, L"Xbox Wireless Controller", 105.0f, 0);

        Assert::AreEqual (std::wstring (L"Xbox Wi\x2026troller"), out);
        Assert::AreEqual ((size_t) 1, (size_t) std::count (out.begin(), out.end(), L'\x2026'), L"one ellipsis");
        Assert::IsTrue   ((float) out.length() * kGlyph <= 105.0f, L"and it fits");
    }


    TEST_METHOD (MiddleNeverCutsTheKeptSuffix)
    {
        MockDxuiTextRenderer   r;
        std::wstring           out = ElideMiddle (r, L"Xbox Wireless Controller +1", 105.0f, 3);

        Assert::AreEqual (std::wstring (L"Xbox W\x2026oller +1"), out, L"the description loses its middle, and \" +1\" stays whole");
        Assert::IsTrue   ((float) out.length() * kGlyph <= 105.0f);
    }


    // With no room for any of the description, the ellipsis still says
    // there is more, and the suffix is kept even where it overflows.
    TEST_METHOD (MiddleWithNoRoomLeavesTheEllipsisAndTheSuffix)
    {
        MockDxuiTextRenderer   r;

        Assert::AreEqual (std::wstring (L"\x2026 +1"), ElideMiddle (r, L"Xbox Wireless Controller +1", 28.0f, 3));
        Assert::AreEqual (std::wstring (L"\x2026 +1"), ElideMiddle (r, L"Xbox Wireless Controller +1", 14.0f, 3));
    }


    //
    //  Degenerate inputs
    //

    TEST_METHOD (AnEmptyStringAndANonsenseWidthAreLeftAlone)
    {
        MockDxuiTextRenderer   r;

        Assert::AreEqual (std::wstring (L""),     Elide (r, L"", 100.0f, DxuiElide::Tail));
        Assert::AreEqual (std::wstring (L"text"), Elide (r, L"text", 0.0f,  DxuiElide::Tail));
        Assert::AreEqual (std::wstring (L"text"), Elide (r, L"text", -5.0f, DxuiElide::PathHead));
    }


    //  10 characters to a line: a break at the last space, a word with none
    //  filling the line, and a name running past the last line ending in an
    //  ellipsis.
    TEST_METHOD (WrapToLines_BreaksAtSpacesFillsWordsAndElidesTheLast)
    {
        MockDxuiTextRenderer       r;
        std::vector<std::wstring>  two  = DxuiTextElide::WrapToLines (r, L"about_tab.0.png", kFont, L"Segoe UI", 70.0f, 2);
        std::vector<std::wstring>  word = DxuiTextElide::WrapToLines (r, L"short name.txt",  kFont, L"Segoe UI", 70.0f, 2);
        std::vector<std::wstring>  fill = DxuiTextElide::WrapToLines (r, L"dot.ted.name.x",  kFont, L"Segoe UI", 70.0f, 2);
        std::vector<std::wstring>  cut  = DxuiTextElide::WrapToLines (r, L"averyveryverylongname.txt", kFont, L"Segoe UI", 70.0f, 2);
        std::vector<std::wstring>  one  = DxuiTextElide::WrapToLines (r, L"short", kFont, L"Segoe UI", 70.0f, 2);

        Assert::AreEqual ((size_t) 2, two.size());
        Assert::AreEqual (std::wstring (L"about_tab."), two[0]);
        Assert::AreEqual (std::wstring (L"0.png"),      two[1]);

        Assert::AreEqual ((size_t) 2, cut.size());
        Assert::AreEqual (std::wstring (L"averyveryv"), cut[0], L"no break: cut inside the word");
        Assert::IsTrue   (cut[1].back() == L'\x2026', L"the last line ends in an ellipsis");

        Assert::AreEqual ((size_t) 1, one.size());
        Assert::AreEqual (std::wstring (L"short"), one[0]);

        Assert::AreEqual (std::wstring (L"short"),    word[0], L"the break is at the space");
        Assert::AreEqual (std::wstring (L"name.txt"), word[1], L"never after the period");

        Assert::AreEqual (std::wstring (L"dot.ted.na"), fill[0], L"no space: the line fills");
        Assert::AreEqual (std::wstring (L"me.x"),       fill[1]);
    }


    //  Ten characters fit a line of the box, and a line is 16 high.
    TEST_METHOD (ToHeight_CutsAtTheLastLineThatFits)
    {
        MockDxuiTextRenderer  r;
        std::wstring          value = L"SWORD, HELM, SHIELD, GLOVES";
        std::wstring          two   = DxuiTextElide::ToHeight (r, value, kFont, L"Segoe UI", 90.0f, 32.0f);
        float                 width  = 0.0f;
        float                 height = 0.0f;

        AssertSucceeded (r.MeasureStringWrapped (two.c_str(), kFont, L"Segoe UI", 90.0f, width, height));

        Assert::AreEqual (value, DxuiTextElide::ToHeight (r, value, kFont, L"Segoe UI", 90.0f, 48.0f));
        Assert::IsTrue   (height <= 32.0f);
        Assert::IsTrue   (two.starts_with (L"SWORD, HELM"));
        Assert::IsTrue   (two.ends_with (L"\x2026") && !two.ends_with (L",\x2026") && !two.ends_with (L" \x2026"));
        Assert::AreEqual (std::wstring (L"\x2026"), DxuiTextElide::ToHeight (r, value, kFont, L"Segoe UI", 90.0f, 8.0f));
    }


    //  A label is wrapped once for its text, font and width; a new width
    //  wraps it again.
    TEST_METHOD (WrapCache_WrapsALabelOnceUntilItsWidthChanges)
    {
        MockDxuiTextRenderer  r;
        DxuiWrapCache         cache;

        std::vector<std::wstring>  first = cache.WrapToLines (r, L"about_tab.0.png", kFont, L"Segoe UI", 70.0f, 2, true, false);

        Assert::IsTrue  (first == DxuiTextElide::WrapToLines (r, L"about_tab.0.png", kFont, L"Segoe UI", 70.0f, 2));
        Assert::AreEqual ((size_t) 1, cache.GetWrapCount());

        cache.WrapToLines (r, L"about_tab.0.png", kFont, L"Segoe UI", 70.0f, 2, true, false);
        Assert::AreEqual ((size_t) 1, cache.GetWrapCount(), L"a second paint doesn't wrap again");

        cache.WrapToLines (r, L"about_tab.0.png", kFont, L"Segoe UI", 90.0f, 2, true, false);
        Assert::AreEqual ((size_t) 2, cache.GetWrapCount(), L"a new width does");

        cache.Clear();
        cache.WrapToLines (r, L"about_tab.0.png", kFont, L"Segoe UI", 70.0f, 2, true, false);
        Assert::AreEqual ((size_t) 3, cache.GetWrapCount());
    }
};