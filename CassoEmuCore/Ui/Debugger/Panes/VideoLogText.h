#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/VideoTiming.h"

struct IoEvent;





////////////////////////////////////////////////////////////////////////////////
//
//  VideoLogText
//
//  The words of the video log's columns: the display mode a set of switches
//  makes, as "Hi-res with text, page 2", and where the beam was.
//
////////////////////////////////////////////////////////////////////////////////

class VideoLogText
{
public:
    //  The first cycle of a scanline's picture. The cycles before it are the
    //  horizontal blanking.
    static constexpr uint32_t  kPictureCycle = VideoTiming::kBlankCyclesPerLine;

    //  What the screen displays, apart from its page and its text's width.
    enum class Screen
    {
        Text,
        LoRes,
        HiRes,
        DoubleLoRes,
        DoubleHiRes,
        kCount,
    };

    static Screen           GetScreen   (uint16_t modeBits);
    static const wchar_t *  GetName     (Screen screen);
    static std::wstring     GetMode     (uint16_t modeBits);
    static const wchar_t *  GetBeam     (uint32_t scanline, uint32_t cycleInLine);
};
