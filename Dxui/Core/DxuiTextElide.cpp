#include "Pch.h"

#include "Core/DxuiTextElide.h"

#include "Core/DxuiUnicodeSymbols.h"
#include "Render/IDxuiTextRenderer.h"




static const wchar_t   s_kEllipsis[]  = { s_kchEllipsis, L'\0' };
static constexpr wchar_t  s_kSeparator = L'\\';





////////////////////////////////////////////////////////////////////////////////
//
//  Fits
//
//  Whether `candidate` measures within the budget.
//
//  A failed measure counts as FITTING: the alternative is trimming a string
//  on the strength of a number the renderer did not actually produce, which
//  turns a transient device problem into visibly wrong text.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTextElide::Fits (IDxuiTextRenderer  & text,
                          const std::wstring & candidate,
                          float                fontDip,
                          const wchar_t      * fontFamily,
                          float                maxWidthDip,
                          bool                 gdiWidths)
{
    HRESULT   hr = S_OK;
    float     w  = 0.0f;
    float     h  = 0.0f;



    hr = gdiWidths ? text.MeasureStringGdi (candidate.c_str(), fontDip, fontFamily, w)
                   : text.MeasureString    (candidate.c_str(), fontDip, fontFamily, w, h);

    if (FAILED (hr))
    {
        return true;
    }

    return w <= maxWidthDip;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ElideTail
//
//  Longest PREFIX that fits once the ellipsis is appended.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiTextElide::ElideTail (IDxuiTextRenderer  & text,
                                       const std::wstring & value,
                                       float                fontDip,
                                       const wchar_t      * fontFamily,
                                       float                maxWidthDip,
                                       bool                 gdiWidths)
{
    size_t   lo  = 0;
    size_t   hi  = value.size();
    size_t   mid = 0;



    while (lo < hi)
    {
        mid = (lo + hi + 1) / 2;

        if (Fits (text, value.substr (0, mid) + s_kEllipsis, fontDip, fontFamily, maxWidthDip, gdiWidths))
        {
            lo = mid;
        }
        else
        {
            hi = mid - 1;
        }
    }

    //  The ellipsis follows the last word, not the space after it, as File
    //  Explorer cuts a name: "spaces in…" rather than "spaces in …".
    while (lo > 0 && iswspace (value[lo - 1]))
    {
        lo--;
    }

    // Not even one character plus the ellipsis fits: the ellipsis alone still
    // indicates there is more here, where an empty box indicates no value.
    return (lo == 0) ? std::wstring (s_kEllipsis)
                     : value.substr (0, lo) + s_kEllipsis;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FitsHeight
//
//  A failed measurement, or one of zero, fits, so that text is never cut
//  because it couldn't be measured.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTextElide::FitsHeight (IDxuiTextRenderer  & text,
                                const std::wstring & candidate,
                                float                fontDip,
                                const wchar_t      * fontFamily,
                                float                maxWidthDip,
                                float                maxHeightDip)
{
    HRESULT  hr     = S_OK;
    float    width  = 0.0f;
    float    height = 0.0f;



    hr = text.MeasureStringWrapped (candidate.c_str(), fontDip, fontFamily, maxWidthDip, width, height);

    return FAILED (hr) || height <= maxHeightDip;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToHeight
//
//  The longest beginning that fits once the ellipsis is appended, without
//  the space or the comma before the ellipsis.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiTextElide::ToHeight (IDxuiTextRenderer  & text,
                                      const std::wstring & value,
                                      float                fontDip,
                                      const wchar_t      * fontFamily,
                                      float                maxWidthDip,
                                      float                maxHeightDip)
{
    size_t   lo  = 0;
    size_t   hi  = value.size();
    size_t   mid = 0;



    if (value.empty() || maxWidthDip <= 0.0f || FitsHeight (text, value, fontDip, fontFamily, maxWidthDip, maxHeightDip))
    {
        return value;
    }

    while (lo < hi)
    {
        mid = (lo + hi + 1) / 2;

        if (FitsHeight (text, value.substr (0, mid) + s_kEllipsis, fontDip, fontFamily, maxWidthDip, maxHeightDip))
        {
            lo = mid;
        }
        else
        {
            hi = mid - 1;
        }
    }

    while (lo > 0 && (iswspace (value[lo - 1]) || value[lo - 1] == L','))
    {
        lo--;
    }

    return value.substr (0, lo) + s_kEllipsis;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WrapToLines
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> DxuiTextElide::WrapToLines (IDxuiTextRenderer  & text,
                                                      const std::wstring & value,
                                                      float                fontDip,
                                                      const wchar_t      * fontFamily,
                                                      float                maxWidthDip,
                                                      int                  maxLines,
                                                      bool                 ellipsis,
                                                      bool                 gdiWidths)
{
    std::vector<std::wstring>  lines;
    std::wstring               rest = value;



    while (!rest.empty() && (int) lines.size() < maxLines)
    {
        size_t  lo    = 1;
        size_t  hi    = rest.size();
        size_t  mid   = 0;
        size_t  cut   = 0;

        if ((int) lines.size() == maxLines - 1 || Fits (text, rest, fontDip, fontFamily, maxWidthDip, gdiWidths))
        {
            //  A rest that fits by the measure the breaks use is kept whole.
            bool  whole = gdiWidths && Fits (text, rest, fontDip, fontFamily, maxWidthDip, true);

            lines.push_back (whole ? rest : ToWidth (text, rest, fontDip, fontFamily, maxWidthDip, ellipsis ? DxuiElide::Tail : DxuiElide::None, 0, gdiWidths));
            break;
        }

        //  The longest start of what is left that fits the width.
        while (lo < hi)
        {
            mid = (lo + hi + 1) / 2;

            if (Fits (text, rest.substr (0, mid), fontDip, fontFamily, maxWidthDip, gdiWidths))
            {
                lo = mid;
            }
            else
            {
                hi = mid - 1;
            }
        }

        //  Back to the last space, as Explorer breaks its names; a word with
        //  no space in reach fills the line and goes on in the next,
        //  periods, hyphens and underscores included. A word that fits up to
        //  the space after it stays: the space may hang past the edge.
        cut = (lo < rest.size() && rest[lo] == L' ') ? lo : rest.find_last_of (L' ', lo - 1);
        cut = (cut != std::wstring::npos && cut > 0) ? cut + 1 : lo;

        lines.push_back (rest.substr (0, cut));
        rest = rest.substr (cut);

        while (!lines.back().empty() && lines.back().back() == L' ')
        {
            lines.back().pop_back();
        }

        while (!rest.empty() && rest.front() == L' ')
        {
            rest.erase (rest.begin());
        }
    }

    return lines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ElidePathHead
//
//  Longest SUFFIX that fits once the ellipsis is prepended, then snapped
//  forward to a separator.
//
//  Snapping only ever SHORTENS the result, so a cut that fits still fits
//  afterwards -- which is why the search can ignore separators entirely and
//  the boundary rule can be applied once at the end.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiTextElide::ElidePathHead (IDxuiTextRenderer  & text,
                                           const std::wstring & value,
                                           float                fontDip,
                                           const wchar_t      * fontFamily,
                                           float                maxWidthDip)
{
    size_t   lo   = 0;
    size_t   hi   = value.size();
    size_t   mid  = 0;
    size_t   snap = std::wstring::npos;



    //  Search for the smallest start index whose suffix fits.
    while (lo < hi)
    {
        mid = (lo + hi) / 2;

        if (Fits (text, s_kEllipsis + value.substr (mid), fontDip, fontFamily, maxWidthDip))
        {
            hi = mid;
        }
        else
        {
            lo = mid + 1;
        }
    }

    if (lo >= value.size())
    {
        return std::wstring (s_kEllipsis);
    }

    //  Prefer a component boundary at or after the fitting point. Later means
    //  shorter, so this cannot overflow what the search just established.
    snap = value.find (s_kSeparator, lo);

    if (snap != std::wstring::npos)
    {
        lo = snap;
    }

    return s_kEllipsis + value.substr (lo);
}





////////////////////////////////////////////////////////////////////////////////
//
//  JoinMiddle
//
//  `kept` characters of `body` around one ellipsis -- the head taking the odd
//  one -- followed by the whole suffix.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiTextElide::JoinMiddle (const std::wstring & body,
                                        size_t               kept,
                                        const std::wstring & suffix)
{
    size_t  head = (kept + 1) / 2;
    size_t  tail = kept / 2;



    return body.substr (0, head) + s_kEllipsis + body.substr (body.size() - tail) + suffix;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ElideMiddle
//
//  The most characters of the body, split between its head and its tail,
//  that fit around the ellipsis with the suffix after them. The suffix is
//  never cut: with no room for any of the body, the result is the ellipsis
//  and the suffix, even where that still overflows.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiTextElide::ElideMiddle (IDxuiTextRenderer  & text,
                                         const std::wstring & value,
                                         float                fontDip,
                                         const wchar_t      * fontFamily,
                                         float                maxWidthDip,
                                         size_t               keptSuffix)
{
    size_t        suffixLen = (std::min) (keptSuffix, value.size());
    std::wstring  body      = value.substr (0, value.size() - suffixLen);
    std::wstring  suffix    = value.substr (value.size() - suffixLen);
    size_t        lo        = 0;
    size_t        hi        = body.size();
    size_t        mid       = 0;



    if (body.empty())
    {
        return value;
    }

    while (lo < hi)
    {
        mid = (lo + hi + 1) / 2;

        if (Fits (text, JoinMiddle (body, mid, suffix), fontDip, fontFamily, maxWidthDip))
        {
            lo = mid;
        }
        else
        {
            hi = mid - 1;
        }
    }

    return JoinMiddle (body, lo, suffix);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToWidth
//
//  The entry point. Returns `value` untouched when it already fits, when the
//  budget is nonsense, or when no elision was asked for.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiTextElide::ToWidth (IDxuiTextRenderer  & text,
                                     const std::wstring & value,
                                     float                fontDip,
                                     const wchar_t      * fontFamily,
                                     float                maxWidthDip,
                                     DxuiElide            mode,
                                     size_t               keptSuffix,
                                     bool                 gdiWidths)
{
    std::wstring   result = value;
    bool           search = false;



    search = (mode != DxuiElide::None)
          && !value.empty()
          && (maxWidthDip > 0.0f)
          && !Fits (text, value, fontDip, fontFamily, maxWidthDip, gdiWidths);

    if (!search)
    {
        return result;
    }

    switch (mode)
    {
        case DxuiElide::PathHead: result = ElidePathHead (text, value, fontDip, fontFamily, maxWidthDip);             break;
        case DxuiElide::Middle:   result = ElideMiddle   (text, value, fontDip, fontFamily, maxWidthDip, keptSuffix); break;

        case DxuiElide::Tail:
        default:                  result = ElideTail     (text, value, fontDip, fontFamily, maxWidthDip, gdiWidths);  break;
    }

    return result;
}
