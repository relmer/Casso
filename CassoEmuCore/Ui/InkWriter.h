#pragma once

#include "Pch.h"

#include "Ui/IInkPen.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InkWriter
//
//  A title in handwriting across a cassette's label, in ballpoint blue: the
//  desk scene's cassette and a tape recording's icon in Casso Explorer.
//
////////////////////////////////////////////////////////////////////////////////

class InkWriter
{
public:
    //  Writes `title` across the box at (`left`, `top`) in two rows: on the
    //  upper row when it fits there comfortably, otherwise broken across both
    //  at the space that balances them best. The letters are never shrunk to
    //  fit; a row too long for the box ends in an ellipsis.
    static void  Write (IInkPen & pen, const std::wstring & title, float left, float top, float width, float height);

    //  Writes `title` on the lower row's line at up to twice Write's letter
    //  size, or smaller so that it fits on one line. A title too long for one
    //  line at Write's size is written as Write writes it.
    static void  WriteLarge (IInkPen & pen, const std::wstring & title, float left, float top, float width, float height);

    //  The ink, with no halo: it is ink on paper, not a caption.
    static constexpr uint32_t  kInkArgb = 0xFF101A5C;

private:
    //  One written letter, as Write lays it out.
    struct Glyph
    {
        wchar_t  ch      = 0;
        float    size    = 0.0f;
        float    rise    = 0.0f;
        float    advance = 0.0f;
        float    slant   = 0.0f;
        float    ink     = 1.0f;
        bool     isHeavy = false;
    };

    static uint32_t  GetSeed    (const std::wstring & title);
    static void      LayOut     (IInkPen & pen, const std::wstring & title, float basePx, uint32_t & seed, std::vector<Glyph> & glyphs);
    static float     GetWidth   (const std::vector<Glyph> & glyphs);
    static void      Split      (const std::vector<Glyph> & glyphs, std::vector<Glyph> & first, std::vector<Glyph> & second);
    static void      Fill       (const std::vector<Glyph> & glyphs, float width, std::vector<Glyph> & first, std::vector<Glyph> & second);
    static void      Fit        (IInkPen & pen, std::vector<Glyph> & row, float width, float basePx, uint32_t & seed);
    static void      DrawRow    (IInkPen & pen, const std::vector<Glyph> & row, float left, float top, float width, float height);
    static float     NextWobble (uint32_t & seed);

    static constexpr float  kHeightRatio = 0.85f;  // of a row's height
    static constexpr float  kLargeScale  = 2.0f;   // WriteLarge's largest letters, over Write's

    //  How far each written letter strays, as fractions: its size, its rise
    //  off the line (of the letter height), its spacing, its lean (as the
    //  tangent of the slant), and how much lighter the ink can come out; and
    //  how often a letter is pressed harder, drawn heavier.
    static constexpr float  kSizeWobble  = 0.10f;
    static constexpr float  kRiseWobble  = 0.08f;
    static constexpr float  kSpaceWobble = 0.18f;
    static constexpr float  kSlantWobble = 0.14f;
    static constexpr float  kPressWobble = 0.25f;
    static constexpr float  kHeavyShare  = 0.3f;
    static constexpr float  kHeavyOffset = 0.03f;  // of the letter size, between a heavy letter's two strokes
    static constexpr float  kRoom        = 0.9f;   // of the width, before a title goes to two rows
    static constexpr float  kSpaceEm     = 0.4f;   // a space between words, at the least
};
