#include "Pch.h"

#include "../Dxui/MockDxuiTextRenderer.h"
#include "Ui/DiskInspector/InspectorWalkthrough.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorWalkthroughDrawTests
//
//  Every drawing call of every step of the inspector's walkthrough, with
//  drives and without, at 96, 120 and 144 dpi: each rectangle and string
//  with its position, size, color and font, the buttons' rectangles, Next's
//  label and whether Back is enabled. Each scenario's record is hashed and
//  compared with the hash of the same record taken before the walkthrough
//  was moved into Dxui, so any change to what the inspector draws fails the
//  test. On a mismatch the full record is written to the test log.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (InspectorWalkthroughDrawTests)
{
public:

    TEST_METHOD (WithDrivesAt96Dpi)
    {
        CheckScenario (true, kBaseDpi, kHashDrives96);
    }



    TEST_METHOD (WithDrivesAt120Dpi)
    {
        CheckScenario (true, kMediumDpi, kHashDrives120);
    }



    TEST_METHOD (WithDrivesAt144Dpi)
    {
        CheckScenario (true, kLargeDpi, kHashDrives144);
    }



    TEST_METHOD (OnAnImageFileAt96Dpi)
    {
        CheckScenario (false, kBaseDpi, kHashFile96);
    }



    TEST_METHOD (OnAnImageFileAt120Dpi)
    {
        CheckScenario (false, kMediumDpi, kHashFile120);
    }



    TEST_METHOD (OnAnImageFileAt144Dpi)
    {
        CheckScenario (false, kLargeDpi, kHashFile144);
    }



private:

    static constexpr UINT      kBaseDpi       = 96;
    static constexpr UINT      kMediumDpi     = 120;
    static constexpr UINT      kLargeDpi      = 144;
    static constexpr LONG      kWindowWDip    = 1600;
    static constexpr LONG      kWindowHDip    = 1000;
    static constexpr uint64_t  kFnvBasis      = 14695981039346656037ull;
    static constexpr uint64_t  kFnvPrime      = 1099511628211ull;

    //  Hashes of the records with the card's tail.
    static constexpr uint64_t  kHashDrives96  = 0x2792E900E7DECC94ull;
    static constexpr uint64_t  kHashDrives120 = 0xB6050D04BCDE0B1Full;
    static constexpr uint64_t  kHashDrives144 = 0x03549EF30BD3B048ull;
    static constexpr uint64_t  kHashFile96    = 0x53998B3E9E3F63A7ull;
    static constexpr uint64_t  kHashFile120   = 0xD73D90864D766212ull;
    static constexpr uint64_t  kHashFile144   = 0x71ADEF478AE104D5ull;



    //  Each area's rectangle, in dip, laid out like the inspector's window.
    static RECT GetAreaDip (int area)
    {
        RECT  rect = {};



        switch (static_cast<WalkthroughArea> (area))
        {
            case WalkthroughArea::Platter: rect = {   0,  80,  700,  780 }; break;
            case WalkthroughArea::Toolbar: rect = {   0,   0, 1600,   80 }; break;
            case WalkthroughArea::Track:   rect = { 700,  80, 1600,  200 }; break;
            case WalkthroughArea::Tabs:    rect = { 700, 200, 1600,  780 }; break;
            case WalkthroughArea::Strip:   rect = {   0, 780, 1600, 1000 }; break;
            case WalkthroughArea::None:                                     break;
        }

        return rect;
    }



    static RECT ScaleRect (const RECT & dip, UINT dpi)
    {
        return { MulDiv (dip.left, (int) dpi, (int) kBaseDpi), MulDiv (dip.top,    (int) dpi, (int) kBaseDpi),
                 MulDiv (dip.right, (int) dpi, (int) kBaseDpi), MulDiv (dip.bottom, (int) dpi, (int) kBaseDpi) };
    }



    static std::wstring FormatRect (const RECT & rect)
    {
        return std::format (L"[{},{},{},{}]", rect.left, rect.top, rect.right, rect.bottom);
    }



    static std::wstring FormatCall (const RecordedTextCall & call)
    {
        return std::format (L"{} \"{}\" {:.3f},{:.3f} {:.3f}x{:.3f} #{:08X} {:.3f} {} h{} v{} w{} {}\n",
                            (int) call.kind, call.text, call.x, call.y, call.width, call.height, call.argb,
                            call.fontSizeDip, call.fontFamily, (int) call.hAlign, (int) call.vAlign, (int) call.weight,
                            call.wrap ? L"wrap" : L"nowrap");
    }



    static uint64_t HashText (const std::wstring & text)
    {
        uint64_t  hash = kFnvBasis;



        for (wchar_t ch : text)
        {
            hash = (hash ^ (uint64_t) ch) * kFnvPrime;
        }

        return hash;
    }



    //  The record of every step: the calls the card painted, then the
    //  buttons as the window lays them out.
    static std::wstring RecordScenario (bool hasDrives, UINT dpi)
    {
        DxuiWalkthrough       walkthrough;
        MockDxuiTextRenderer  text;
        DxuiTheme             theme    = DxuiTheme::Dark();
        DxuiDpiScaler         scaler;
        RECT                  windowPx = ScaleRect ({ 0, 0, kWindowWDip, kWindowHDip }, dpi);
        std::wstring          record;
        int                   count    = (int) InspectorWalkthrough::GetSteps().size();
        int                   step     = 0;



        scaler.SetDpi (dpi);
        walkthrough.SetAreaSource ([dpi] (int area) { return ScaleRect (GetAreaDip (area), dpi); });
        walkthrough.Open (InspectorWalkthrough::BuildSteps (hasDrives));

        for (step = 0; step < count; step++)
        {
            text.Reset();
            walkthrough.PaintCard (text, theme, scaler, windowPx);

            record += std::format (L"step {}\n", step);

            //  The hashes were taken before the mock recorded lines, so
            //  lines are left out of the record.
            for (const RecordedTextCall & call : text.Calls())
            {
                if (call.kind != RecordedTextKind::DrawLine)
                {
                    record += FormatCall (call);
                }
            }

            record += std::format (L"close {} back {} {} next {} {}\n",
                                   FormatRect (walkthrough.GetButtonRect (DxuiWalkthroughButton::Close)),
                                   FormatRect (walkthrough.GetButtonRect (DxuiWalkthroughButton::Back)),
                                   (walkthrough.GetStep() > 0) ? L"enabled" : L"disabled",
                                   FormatRect (walkthrough.GetButtonRect (DxuiWalkthroughButton::Next)),
                                   walkthrough.IsLastStep() ? L"Done" : L"Next");

            walkthrough.Next();
        }

        return record;
    }



    static void CheckScenario (bool hasDrives, UINT dpi, uint64_t expected)
    {
        std::wstring  record = RecordScenario (hasDrives, dpi);
        uint64_t      actual = HashText (record);



        Assert::IsFalse (record.empty(), L"the walkthrough drew nothing");

        if (actual != expected)
        {
            Logger::WriteMessage (std::format (L"hash 0x{:016X}ull\n", actual).c_str());
            Logger::WriteMessage (record.c_str());
        }

        Assert::IsTrue (actual == expected, L"the walkthrough's drawing changed; the record is in the test log");
    }
};
