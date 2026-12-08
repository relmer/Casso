#include "Pch.h"

#include "Ui/InkWriter.h"
#include "Core/UnicodeSymbols.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  RecordingInkPen
//
//  Every letter is half its size wide, and a line is 1.25 times its size
//  tall with its baseline at its size. Each letter drawn, and where, is
//  added to `strokes`.
//
////////////////////////////////////////////////////////////////////////////////

class RecordingInkPen : public IInkPen
{
public:
    struct Stroke
    {
        wchar_t  letter = 0;
        float    x      = 0.0f;
        float    top    = 0.0f;
        float    size   = 0.0f;
        uint32_t argb   = 0;
        float    slant  = 0.0f;
    };

    float  MeasureLetter (wchar_t letter, float sizePx) override
    {
        (void) letter;
        return sizePx * 0.5f;
    }

    void   MeasureLine (float sizePx, float & outHeight, float & outBaseline) override
    {
        outHeight   = sizePx * 1.25f;
        outBaseline = sizePx;
    }

    void   DrawLetter (wchar_t letter, float x, float top, float width, float height, float sizePx,
                       uint32_t argb, float slant, float pivotY) override
    {
        (void) width;
        (void) height;
        (void) pivotY;
        strokes.push_back ({ letter, x, top, sizePx, argb, slant });
    }

    //  The letters drawn, once each: a heavy letter is drawn twice.
    std::wstring  GetText (float fromTop, float toTop) const
    {
        std::wstring    text;
        const Stroke  * last = nullptr;



        for (const Stroke & stroke : strokes)
        {
            bool  again = last != nullptr && last->letter == stroke.letter && stroke.x - last->x < stroke.size * 0.1f;

            if (stroke.top >= fromTop && stroke.top < toTop && !again)
            {
                text += stroke.letter;
            }

            last = &stroke;
        }

        return text;
    }

    std::vector<Stroke>  strokes;
};





////////////////////////////////////////////////////////////////////////////////
//
//  InkWriterTests
//
//  The title written across a cassette's label in one or two rows, the same
//  way every time.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (InkWriterTests)
{
public:

    //  A box 100 wide and 40 tall, at (10, 20): rows 20 tall, letters about
    //  17 tall and 8.5 wide.
    static constexpr float  kLeft   = 10.0f;
    static constexpr float  kTop    = 20.0f;
    static constexpr float  kWidth  = 100.0f;
    static constexpr float  kHeight = 40.0f;


    TEST_METHOD (ShortTitle_IsOneRowInsideTheBox)
    {
        RecordingInkPen  pen;



        InkWriter::Write (pen, L"Lemonade", kLeft, kTop, kWidth, kHeight);

        Assert::AreEqual (std::wstring (L"Lemonade"), pen.GetText (0.0f, kTop + kHeight * 0.25f), L"The title is on the upper row");
        Assert::AreEqual (std::wstring(), pen.GetText (kTop + kHeight * 0.25f, 1000.0f), L"and nothing is on the lower");

        for (const RecordingInkPen::Stroke & stroke : pen.strokes)
        {
            Assert::IsTrue (stroke.x >= kLeft && stroke.x + stroke.size * 0.5f <= kLeft + kWidth + 1.0f, L"Every letter is inside the box");
            Assert::IsTrue ((stroke.argb & 0x00FFFFFF) == (InkWriter::kInkArgb & 0x00FFFFFF), L"in ballpoint blue");
        }
    }


    TEST_METHOD (LongerTitle_BreaksAtASpace)
    {
        RecordingInkPen  pen;



        InkWriter::Write (pen, L"Lemonade Stand", kLeft, kTop, kWidth, kHeight);

        Assert::AreEqual (std::wstring (L"Lemonade"), pen.GetText (0.0f, kTop + kHeight * 0.25f), L"The first word is on the upper row");
        Assert::AreEqual (std::wstring (L"Stand"), pen.GetText (kTop + kHeight * 0.25f, 1000.0f), L"and the second on the lower, without the space");
    }


    TEST_METHOD (TooLongATitle_EndsInAnEllipsis)
    {
        RecordingInkPen  pen;
        std::wstring     lower;



        InkWriter::Write (pen, L"Lemonade Stand and Other Games for the Apple II", kLeft, kTop, kWidth, kHeight);

        lower = pen.GetText (kTop + kHeight * 0.25f, 1000.0f);

        Assert::IsFalse (lower.empty(), L"Both rows are written");
        Assert::AreEqual (s_kchEllipsis, lower.back(), L"and the lower row ends in an ellipsis");
    }


    TEST_METHOD (SameTitle_IsWrittenTheSameWay)
    {
        RecordingInkPen  first;
        RecordingInkPen  second;
        RecordingInkPen  other;



        InkWriter::Write (first,  L"Lemonade", kLeft, kTop, kWidth, kHeight);
        InkWriter::Write (second, L"Lemonade", kLeft, kTop, kWidth, kHeight);
        InkWriter::Write (other,  L"Lemonadf", kLeft, kTop, kWidth, kHeight);

        Assert::AreEqual (first.strokes.size(), second.strokes.size());

        for (size_t i = 0; i < first.strokes.size(); i++)
        {
            Assert::AreEqual (first.strokes[i].x,     second.strokes[i].x);
            Assert::AreEqual (first.strokes[i].top,   second.strokes[i].top);
            Assert::AreEqual (first.strokes[i].size,  second.strokes[i].size);
            Assert::AreEqual (first.strokes[i].slant, second.strokes[i].slant);
        }

        Assert::AreNotEqual (first.strokes[0].size, other.strokes[0].size, L"while another title wobbles differently");
    }


    //  Write's letters are 17 tall, on rows 20 tall. The lower row's line is
    //  where its baseline lands: 20 + (20 - 21.25) / 2 + 17 below the box's
    //  top.
    static constexpr float  kBasePx     = 17.0f;
    static constexpr float  kLowerLineY = kTop + 20.0f - 0.625f + 17.0f;


    TEST_METHOD (WriteLarge_ShortTitle_IsTwiceTheSizeOnTheLowerLine)
    {
        RecordingInkPen  pen;



        InkWriter::WriteLarge (pen, L"Hi", kLeft, kTop, kWidth, kHeight);

        Assert::AreEqual (std::wstring (L"Hi"), pen.GetText (0.0f, 1000.0f));

        for (const RecordingInkPen::Stroke & stroke : pen.strokes)
        {
            float  baseline = stroke.top + 2.0f * kBasePx;

            Assert::IsTrue (stroke.size >= 2.0f * kBasePx * 0.9f && stroke.size <= 2.0f * kBasePx * 1.1f, L"Each letter is twice Write's size");
            Assert::IsTrue (fabsf (baseline - kLowerLineY) <= 2.0f * kBasePx * 0.08f + 0.01f, L"with its baseline on the lower line");
        }
    }


    TEST_METHOD (WriteLarge_LongerTitle_ShrinksToFitOneLine)
    {
        RecordingInkPen  pen;
        float            smallest = FLT_MAX;
        float            rowTop   = -1.0f;



        InkWriter::WriteLarge (pen, L"Lemonade", kLeft, kTop, kWidth, kHeight);

        for (const RecordingInkPen::Stroke & stroke : pen.strokes)
        {
            smallest = (std::min) (smallest, stroke.size);
            rowTop   = (rowTop < 0.0f) ? stroke.top : rowTop;

            Assert::IsTrue (stroke.x + stroke.size * 0.5f <= kLeft + kWidth + 1.0f, L"Every letter fits across the box");
            Assert::IsTrue (fabsf (stroke.top - rowTop) <= stroke.size * 0.2f, L"on one line");
        }

        Assert::IsTrue (smallest > kBasePx * 1.1f, L"larger than Write's letters");
        Assert::IsTrue (smallest < 2.0f * kBasePx * 0.9f, L"and smaller than twice their size");
    }


    TEST_METHOD (WriteLarge_TitleTooLongForOneLine_IsWrittenAsWriteDoes)
    {
        RecordingInkPen  large;
        RecordingInkPen  plain;



        InkWriter::WriteLarge (large, L"Lemonade Stand", kLeft, kTop, kWidth, kHeight);
        InkWriter::Write      (plain, L"Lemonade Stand", kLeft, kTop, kWidth, kHeight);

        Assert::AreEqual (plain.strokes.size(), large.strokes.size());

        for (size_t i = 0; i < plain.strokes.size(); i++)
        {
            Assert::AreEqual (plain.strokes[i].x,    large.strokes[i].x);
            Assert::AreEqual (plain.strokes[i].top,  large.strokes[i].top);
            Assert::AreEqual (plain.strokes[i].size, large.strokes[i].size);
        }
    }
};
