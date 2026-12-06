#include "Pch.h"

#include "Ui/InkWriter.h"
#include "Core/UnicodeSymbols.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InkWriter::Write
//
//  The wobble is seeded from the title, so a title is written the same way
//  every time.
//
////////////////////////////////////////////////////////////////////////////////

void InkWriter::Write (IInkPen & pen, const std::wstring & title, float left, float top, float width, float height)
{
    std::vector<Glyph>               glyphs;
    std::vector<std::vector<Glyph>>  rows;
    float                            rowH   = height * 0.5f;
    float                            basePx = rowH * kHeightRatio;
    float                            room   = width * kRoom;
    uint32_t                         seed   = GetSeed (title);



    LayOut (pen, title, basePx, seed, glyphs);

    if (GetWidth (glyphs) <= room)
    {
        rows.push_back (glyphs);
    }
    else
    {
        rows.resize (2);
        Split (glyphs, rows[0], rows[1]);

        // Too long for two even rows: fill the first and run the rest on,
        // so only the very end is lost to the ellipsis.
        if (GetWidth (rows[0]) > width || GetWidth (rows[1]) > width)
        {
            Fill (glyphs, width, rows[0], rows[1]);
        }
    }

    for (size_t r = 0; r < rows.size(); r++)
    {
        Fit     (pen, rows[r], width, basePx, seed);
        DrawRow (pen, rows[r], left, top + (float) r * rowH, width, rowH);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InkWriter::WriteLarge
//
//  The letters' width grows with their size, so the size that fits is the
//  ratio of the room to the width at Write's size. The row is placed so its
//  baseline lands where the lower row's lands in Write.
//
////////////////////////////////////////////////////////////////////////////////

void InkWriter::WriteLarge (IInkPen & pen, const std::wstring & title, float left, float top, float width, float height)
{
    std::vector<Glyph>  glyphs;
    float               rowH     = height * 0.5f;
    float               basePx   = rowH * kHeightRatio;
    float               written  = 0.0f;
    float               fitPx    = basePx * kLargeScale;
    float               lineH    = 0.0f;
    float               baseline = 0.0f;
    float               lineY    = 0.0f;
    uint32_t            start    = GetSeed (title);
    uint32_t            seed     = start;



    LayOut (pen, title, basePx, seed, glyphs);
    written = GetWidth (glyphs);

    if (written > 0.0f)
    {
        fitPx = (std::min) (fitPx, basePx * width * kRoom / written);
    }

    if (fitPx < basePx)
    {
        Write (pen, title, left, top, width, height);
        return;
    }

    pen.MeasureLine (basePx, lineH, baseline);
    lineY = top + rowH + (rowH - lineH) * 0.5f + baseline;

    glyphs.clear();
    seed = start;
    LayOut (pen, title, fitPx, seed, glyphs);

    pen.MeasureLine (fitPx, lineH, baseline);
    DrawRow (pen, glyphs, left, lineY - baseline, width, lineH);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InkWriter::GetSeed
//
//  The wobble's starting value, a hash of the title (FNV-1a).
//
////////////////////////////////////////////////////////////////////////////////

uint32_t InkWriter::GetSeed (const std::wstring & title)
{
    uint32_t  seed = 0x811C9DC5;



    for (wchar_t ch : title)
    {
        seed = (seed ^ (uint32_t) ch) * 0x01000193;
    }

    return seed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InkWriter::LayOut
//
//  Each letter varies as handwriting does: a little larger or smaller than
//  the last, a little above or below the line, a little further or closer,
//  at a different lean, pressed a little harder or lighter, now and then
//  heavier.
//  So no two of the same letter come out alike. The wobble is drawn from
//  `seed`, so a title is written the same way every time.
//
////////////////////////////////////////////////////////////////////////////////

void InkWriter::LayOut (IInkPen & pen, const std::wstring & title, float basePx, uint32_t & seed, std::vector<Glyph> & glyphs)
{
    for (wchar_t ch : title)
    {
        Glyph  glyph;
        float  w     = 0.0f;

        glyph.ch   = ch;
        glyph.size = basePx * (1.0f + kSizeWobble * NextWobble (seed));

        w = pen.MeasureLetter (ch, glyph.size);

        glyph.rise    = basePx * kRiseWobble * NextWobble (seed);
        glyph.advance = w * (1.0f + kSpaceWobble * NextWobble (seed));

        // A space alone measures as nothing, so it is a good part of an em
        // and only ever grows, and words never run together.
        if (ch == L' ')
        {
            glyph.advance = glyph.size * (kSpaceEm + kSpaceWobble * 0.5f * (1.0f + NextWobble (seed)));
        }

        glyph.slant   = kSlantWobble * NextWobble (seed);
        glyph.ink     = 1.0f - kPressWobble * 0.5f * (1.0f + NextWobble (seed));
        glyph.isHeavy = (NextWobble (seed) + 1.0f) * 0.5f < kHeavyShare;

        glyphs.push_back (glyph);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InkWriter::GetWidth
//
////////////////////////////////////////////////////////////////////////////////

float InkWriter::GetWidth (const std::vector<Glyph> & glyphs)
{
    float  total = 0.0f;



    for (const Glyph & glyph : glyphs)
    {
        total += glyph.advance;
    }

    return total;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InkWriter::Split
//
//  Breaks a line in two at the space where the longer half is shortest,
//  dropping the space. A title with no space breaks where the halves come
//  nearest even.
//
////////////////////////////////////////////////////////////////////////////////

void InkWriter::Split (const std::vector<Glyph> & glyphs, std::vector<Glyph> & first, std::vector<Glyph> & second)
{
    float   total    = GetWidth (glyphs);
    float   before   = 0.0f;
    float   best     = FLT_MAX;
    size_t  at       = glyphs.size() / 2;
    bool    isSpace  = false;
    bool    hasSpace = std::any_of (glyphs.begin(), glyphs.end(), [] (const Glyph & g) { return g.ch == L' '; });



    for (size_t k = 0; k < glyphs.size(); k++)
    {
        float  longer = std::max (before, total - before - glyphs[k].advance);

        if ((!hasSpace || glyphs[k].ch == L' ') && longer < best)
        {
            best    = longer;
            at      = k;
            isSpace = glyphs[k].ch == L' ';
        }

        before += glyphs[k].advance;
    }

    first.assign  (glyphs.begin(), glyphs.begin() + (ptrdiff_t) at);
    second.assign (glyphs.begin() + (ptrdiff_t) at + (isSpace ? 1 : 0), glyphs.end());
}





////////////////////////////////////////////////////////////////////////////////
//
//  InkWriter::Fill
//
//  Breaks a line at the last space where the first row is within
//  `width`, dropping the space -- or, if no word fits, at the last letter
//  that does.
//
////////////////////////////////////////////////////////////////////////////////

void InkWriter::Fill (const std::vector<Glyph> & glyphs, float width, std::vector<Glyph> & first, std::vector<Glyph> & second)
{
    float   used    = 0.0f;
    size_t  fits    = 0;
    size_t  at      = 0;
    bool    isSpace = false;



    for (size_t k = 0; k < glyphs.size() && used + glyphs[k].advance <= width; k++)
    {
        used += glyphs[k].advance;
        fits  = k + 1;

        if (k + 1 < glyphs.size() && glyphs[k + 1].ch == L' ')
        {
            at = k + 1;
        }
    }

    isSpace = at > 0;
    at      = isSpace ? at : fits;

    first.assign  (glyphs.begin(), glyphs.begin() + (ptrdiff_t) at);
    second.assign (glyphs.begin() + (ptrdiff_t) std::min (glyphs.size(), at + (isSpace ? 1 : 0)), glyphs.end());
}





////////////////////////////////////////////////////////////////////////////////
//
//  InkWriter::Fit
//
//  Letters come off the end of a row too long for the cell, and any space
//  then at its end, until it and an ellipsis fit.
//
////////////////////////////////////////////////////////////////////////////////

void InkWriter::Fit (IInkPen & pen, std::vector<Glyph> & row, float width, float basePx, uint32_t & seed)
{
    std::vector<Glyph>  ellipsis;



    if (GetWidth (row) <= width)
    {
        return;
    }

    LayOut (pen, std::wstring (1, s_kchEllipsis), basePx, seed, ellipsis);

    while (!row.empty() && (GetWidth (row) + GetWidth (ellipsis) > width || row.back().ch == L' '))
    {
        row.pop_back();
    }

    row.insert (row.end(), ellipsis.begin(), ellipsis.end());
}





////////////////////////////////////////////////////////////////////////////////
//
//  InkWriter::DrawRow
//
//  One row of letters, centered across the cell, each at its size, rise,
//  lean and pressure. A heavy letter is gone over twice, a hair apart, as a
//  pen pressed harder makes a wider stroke.
//
////////////////////////////////////////////////////////////////////////////////

void InkWriter::DrawRow (IInkPen & pen, const std::vector<Glyph> & row, float left, float top, float width, float height)
{
    float  x     = left + (width - GetWidth (row)) * 0.5f;
    float  pivot = top + height * 0.75f;



    for (const Glyph & glyph : row)
    {
        uint32_t  alpha = (uint32_t) (glyph.ink * 255.0f + 0.5f);
        uint32_t  argb  = (alpha << 24) | (kInkArgb & 0x00FFFFFF);

        for (int pass = 0; pass < (glyph.isHeavy ? 2 : 1); pass++)
        {
            pen.DrawLetter (glyph.ch, x + (float) pass * glyph.size * kHeavyOffset, top + glyph.rise,
                            glyph.advance + glyph.size, height, glyph.size, argb, glyph.slant, pivot);
        }

        x += glyph.advance;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InkWriter::NextWobble
//
//  The next of a seeded run of values from -1 to 1 (xorshift).
//
////////////////////////////////////////////////////////////////////////////////

float InkWriter::NextWobble (uint32_t & seed)
{
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;

    return (float) (seed & 0xFFFF) / 32767.5f - 1.0f;
}

