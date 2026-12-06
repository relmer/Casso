#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IInkPen
//
//  The surface InkWriter writes on, one letter at a time, in a handwriting
//  face. The desk scene's cassette writes through its text renderer, and a
//  tape recording's icon writes into a bitmap.
//
////////////////////////////////////////////////////////////////////////////////

class IInkPen
{
public:
    //  A handwriting face that ships with Windows 10 and later.
    static constexpr const wchar_t *  kpszFace = L"Ink Free";

    virtual ~IInkPen () = default;

    //  How far `letter` advances at `sizePx`.
    virtual float  MeasureLetter (wchar_t letter, float sizePx) = 0;

    //  A line's height at `sizePx`, and its baseline below the line's top.
    virtual void   MeasureLine   (float sizePx, float & outHeight, float & outBaseline) = 0;

    //  `letter` with its left edge at `x`, centered down the box from `top` to
    //  `top + height`, its vertical strokes leaning right by `slant` (a
    //  tangent) about the line at `pivotY`.
    virtual void   DrawLetter    (wchar_t letter, float x, float top, float width, float height, float sizePx,
                                  uint32_t argb, float slant, float pivotY) = 0;
};
