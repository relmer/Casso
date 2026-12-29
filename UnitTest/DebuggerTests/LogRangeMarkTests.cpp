#include "Pch.h"

#include "Ui/Debugger/Panes/LogRangeMark.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  LogRangeMarkTests
//
//  The cycles marked in a log's list, through zooms, selections, and resets.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (LogRangeMarkTests)
    {
    public:
        using State = CommGraphZoom::State;

        static constexpr State  kZoom  = { 1000, 5000 };
        static constexpr State  kMoves = { 400, std::nullopt };


        TEST_METHOD (AZoomIsTheRangeUntilAnother)
        {
            LogRangeMark  mark;



            mark.OnNavigated (kMoves);
            Assert::IsFalse (mark.Get().has_value(), L"the graph moves with the row");

            mark.OnNavigated (kZoom);
            Assert::IsTrue (mark.Get() == LogRangeMark::Range (5000, 6000));

            mark.OnNavigated ({ 100, 200 });
            Assert::IsTrue (mark.Get() == LogRangeMark::Range (200, 300));

            mark.OnNavigated (kMoves);
            Assert::IsFalse (mark.Get().has_value(), L"back to before the zooms");
        }


        TEST_METHOD (SelectingARowKeepsTheRange)
        {
            LogRangeMark  mark;



            mark.OnNavigated (kZoom);

            Assert::IsTrue (mark.Follow (kZoom, 5500) == kZoom, L"in the range, the graph stays");
            Assert::IsTrue (mark.Follow (kZoom, 6000) == State { 1000, std::nullopt }, L"past it, the graph goes to the row");
            Assert::IsTrue (mark.Get() == LogRangeMark::Range (5000, 6000));

            mark.OnNavigated (kMoves);
            Assert::IsTrue (mark.Get().has_value(), L"another span, with the graph away from the range");
            Assert::IsTrue (mark.Follow (kMoves, 5000) == kZoom, L"back at the range");
        }


        TEST_METHOD (AResetRemovesTheRange)
        {
            LogRangeMark  mark;



            mark.OnNavigated (kZoom);
            (void) mark.Follow (kZoom, std::nullopt);
            Assert::IsTrue (mark.Get().has_value(), L"newer rows have the graph");

            mark.Clear();
            Assert::IsFalse (mark.Get().has_value());
            Assert::IsTrue  (mark.Follow (kMoves, 5500) == kMoves);
        }
    };
}
