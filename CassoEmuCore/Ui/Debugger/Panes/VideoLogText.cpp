#include "Pch.h"

#include "Ui/Debugger/Panes/VideoLogText.h"

#include "Debugger/IoEventLog.h"
#include "Machines/Apple2/Common/VideoTiming.h"





////////////////////////////////////////////////////////////////////////////////
//
//  VideoLogText::GetScreen
//
//  The double modes need 80COL as well as double hi-res, as the display
//  does.
//
////////////////////////////////////////////////////////////////////////////////

VideoLogText::Screen VideoLogText::GetScreen (uint16_t modeBits)
{
    bool  isDouble = (modeBits & IoEventLog::kDhires) != 0 && (modeBits & IoEventLog::k80Col) != 0;



    if ((modeBits & IoEventLog::kText) != 0)
    {
        return Screen::Text;
    }

    if ((modeBits & IoEventLog::kHires) != 0)
    {
        return isDouble ? Screen::DoubleHiRes : Screen::HiRes;
    }

    return isDouble ? Screen::DoubleLoRes : Screen::LoRes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoLogText::GetName
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * VideoLogText::GetName (Screen screen)
{
    static constexpr const wchar_t * kNames[] = { L"Text", L"Lo-res", L"Hi-res", L"Double lo-res", L"Double hi-res" };



    return ((size_t) screen < std::size (kNames)) ? kNames[(size_t) screen] : L"";
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoLogText::GetMode
//
////////////////////////////////////////////////////////////////////////////////

std::wstring VideoLogText::GetMode (uint16_t modeBits)
{
    Screen        screen  = GetScreen (modeBits);
    bool          isMixed = screen != Screen::Text && (modeBits & IoEventLog::kMixed) != 0;
    std::wstring  text    = GetName (screen);



    if (isMixed)
    {
        text += L" with text";
    }

    if ((screen == Screen::Text || isMixed) && (modeBits & IoEventLog::k80Col) != 0)
    {
        text += L", 80 columns";
    }

    if ((modeBits & IoEventLog::kPage2) != 0)
    {
        text += L", page 2";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  VideoLogText::GetBeam
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * VideoLogText::GetBeam (uint32_t scanline, uint32_t cycleInLine)
{
    if (scanline >= VideoTiming::kVblankStartScanline)
    {
        return L"Vertical blanking";
    }

    return (cycleInLine < kPictureCycle) ? L"Horizontal blanking" : L"In the picture";
}
