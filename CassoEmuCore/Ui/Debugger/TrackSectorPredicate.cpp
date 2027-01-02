#include "Pch.h"

#include "Ui/Debugger/TrackSectorPredicate.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IsAsciiSpace
//
//  A whitespace test that does not depend on the C locale.
//
////////////////////////////////////////////////////////////////////////////////

bool TrackSectorPredicate::IsAsciiSpace (wchar_t ch) noexcept
{
    return ch == L' '  ||
           ch == L'\t' ||
           ch == L'\r' ||
           ch == L'\n';
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryParseDecimalQt
//
//  Parses `whole '.' frac` into an integer quarter-track count
//  (whole * 4 + quarterIndex). Only the four exact fractional
//  forms "0", "25", "5", and "75" are accepted; with anything else
//  the whole token is left out. Returns true on success.
//
////////////////////////////////////////////////////////////////////////////////

bool TrackSectorPredicate::TryParseDecimalQt (std::wstring_view tok, int & outQt) noexcept
{
    HRESULT            hr      = S_OK;
    size_t             dot     = 0;
    int                whole   = 0;
    int                qtIndex = -1;
    size_t             i       = 0;
    wchar_t            c       = 0;
    std::wstring_view  frac;
    bool               ok      = false;



    dot = tok.find (L'.');
    CBR (dot != std::wstring_view::npos && dot != 0);

    for (i = 0; i < dot; i++)
    {
        c = tok[i];
        CBR (c >= L'0' && c <= L'9');
        CBR (whole <= kMaxWhole);

        whole = whole * 10 + (int) (c - L'0');
    }

    frac = tok.substr (dot + 1);

    if      (frac == L"0")  { qtIndex = 0; }
    else if (frac == L"25") { qtIndex = 1; }
    else if (frac == L"5")  { qtIndex = 2; }
    else if (frac == L"75") { qtIndex = 3; }
    else                    { CBR (false); }

    outQt = whole * TrackSectorPredicate::kQuarterTracksPerTrack + qtIndex;
    ok    = true;

Error:
    return ok;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryParseDecimalInt
//
//  Strict non-negative decimal integer. Returns true on success.
//
////////////////////////////////////////////////////////////////////////////////

bool TrackSectorPredicate::TryParseDecimalInt (std::wstring_view tok, int & outVal) noexcept
{
    HRESULT  hr       = S_OK;
    int      v        = 0;
    bool     ok       = false;
    bool     hasToken = false;



    hasToken = !tok.empty();
    CBR (hasToken);

    //  A number past any cap fails before it can overflow and wrap to one
    //  that passes.
    for (wchar_t ch : tok)
    {
        CBR (ch >= L'0' && ch <= L'9');
        CBR (v <= kMaxParsedValue);

        v = v * 10 + (int) (ch - L'0');
    }

    outVal = v;
    ok     = true;

Error:
    return ok;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryParseValue
//
//  Parses either a bare integer or a decimal quarter-track value.
//  Output is in quarter-track units when `isQt` comes back true,
//  otherwise in the natural units of the surrounding token.
//
////////////////////////////////////////////////////////////////////////////////

bool TrackSectorPredicate::TryParseValue (std::wstring_view tok,
                                          int &              outVal,
                                          bool &             outIsQt) noexcept
{
    int   qt  = 0;
    int   val = 0;
    bool  ok  = false;



    if (TryParseDecimalQt (tok, qt))
    {
        outVal  = qt;
        outIsQt = true;
        ok      = true;
    }
    else if (TryParseDecimalInt (tok, val))
    {
        outVal  = val;
        outIsQt = false;
        ok      = true;
    }

    return ok;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrimSpan
//
//  Trims leading / trailing whitespace from [begin, end) and
//  returns the trimmed substring view into `expr`. Updates the
//  in/out offsets to reflect the trimmed half-open range so the
//  caller can record a RejectedSpan covering exactly the token
//  text, without the whitespace or commas around it.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring_view TrackSectorPredicate::TrimSpan (std::wstring_view expr, int & ioBegin, int & ioEnd)
{
    while (ioBegin < ioEnd && IsAsciiSpace (expr[(size_t) ioBegin]))
    {
        ioBegin++;
    }

    while (ioEnd > ioBegin && IsAsciiSpace (expr[(size_t) (ioEnd - 1)]))
    {
        ioEnd--;
    }

    return expr.substr ((size_t) ioBegin, (size_t) (ioEnd - ioBegin));
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetValueCap
//
//  Returns the exclusive upper bound for a parsed value given the
//  parser mode and whether the value is a quarter-track. Sector
//  mode caps at 16 (DOS 3.3); track mode caps at 40 whole or 160
//  quarter-tracks. A value at or past the cap is left out, and its
//  span listed.
//
////////////////////////////////////////////////////////////////////////////////

int TrackSectorPredicate::GetValueCap (TrackSectorPredicate::Mode mode, bool isQt) noexcept
{
    int  cap = 0;



    if (mode == TrackSectorPredicate::Mode::Sector)
    {
        //  A sector has no quarters: a quarter-track value is out of range.
        cap = isQt ? 0 : TrackSectorPredicate::kMaxSectorExclusive;
    }
    else
    {
        cap = isQt
                  ? TrackSectorPredicate::kMaxQuarterTrackExclusive
                  : TrackSectorPredicate::kMaxWholeTrackExclusive;
    }

    return cap;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Parse
//
//  Tokenizes the expression on commas, trims each token, classifies
//  it as a single value or a `lo-hi` range, and accumulates the
//  matching Range entry. Malformed tokens are dropped, and their
//  UTF-16 [begin, end) offsets go in the list of tokens not taken.
//
////////////////////////////////////////////////////////////////////////////////

TrackSectorPredicate TrackSectorPredicate::Parse (std::wstring_view expr, Mode mode)
{
    TrackSectorPredicate   pred;
    int                    cursor       = 0;
    int                    exprEnd      = (int) expr.size();
    int                    tokStart     = 0;
    int                    trimmedBegin = 0;
    int                    trimmedEnd   = 0;
    bool                   sawAnyToken  = false;
    bool                   isQt         = false;
    bool                   hiIsQt       = false;
    bool                   isParsed     = false;
    int                    val          = 0;
    int                    hiVal        = 0;
    size_t                 dashPos      = 0;
    int                    cap          = 0;



    while (cursor <= exprEnd)
    {
        if (cursor == exprEnd || expr[(size_t) cursor] == L',')
        {
            std::wstring_view  trimmed;

            trimmedBegin = tokStart;
            trimmedEnd   = cursor;

            trimmed = TrimSpan (expr, trimmedBegin, trimmedEnd);

            if (!trimmed.empty())
            {
                sawAnyToken = true;
                dashPos     = trimmed.find (L'-');

                if (dashPos != std::wstring_view::npos && dashPos > 0)
                {
                    std::wstring_view loStr = trimmed.substr (0, dashPos);
                    std::wstring_view hiStr = trimmed.substr (dashPos + 1);

                    // Trim each half individually so "0 - 2" works.
                    while (!loStr.empty() && IsAsciiSpace (loStr.back()))  { loStr.remove_suffix (1); }
                    while (!hiStr.empty() && IsAsciiSpace (hiStr.front())) { hiStr.remove_prefix (1); }

                    isParsed = TryParseValue (loStr, val, isQt) && TryParseValue (hiStr, hiVal, hiIsQt);

                    // A whole track at one end and a quarter-track at the
                    // other: the whole track becomes its quarter-tracks,
                    // its first at the low end and its last at the high end.
                    if (isParsed && mode == Mode::Track && isQt != hiIsQt)
                    {
                        val    = isQt   ? val   : val * kQuarterTracksPerTrack;
                        hiVal  = hiIsQt ? hiVal : hiVal * kQuarterTracksPerTrack + kQuarterTracksPerTrack - 1;
                        isQt   = true;
                        hiIsQt = true;
                    }

                    if (isParsed && isQt == hiIsQt)
                    {
                        cap = GetValueCap (mode, isQt);

                        // Both endpoints in range: accept the range.
                        // One endpoint out of range: clamp the in-
                        // range endpoint into [0, cap) and record a
                        // RejectedSpan for the whole token. Both out
                        // of range: drop.
                        if (val >= 0 && val < cap && hiVal >= 0 && hiVal < cap)
                        {
                            pred.m_ranges.push_back ({ val, hiVal, isQt });
                        }
                        else if (val >= 0 && val < cap)
                        {
                            pred.m_ranges.push_back ({ val, cap - 1, isQt });
                            pred.m_rejected.push_back ({ trimmedBegin, trimmedEnd });
                        }
                        else if (hiVal >= 0 && hiVal < cap)
                        {
                            pred.m_ranges.push_back ({ 0, hiVal, isQt });
                            pred.m_rejected.push_back ({ trimmedBegin, trimmedEnd });
                        }
                        else
                        {
                            pred.m_rejected.push_back ({ trimmedBegin, trimmedEnd });
                        }
                    }
                    else
                    {
                        pred.m_rejected.push_back ({ trimmedBegin, trimmedEnd });
                    }
                }
                else
                {
                    if (TryParseValue (trimmed, val, isQt))
                    {
                        cap = GetValueCap (mode, isQt);

                        if (val >= 0 && val < cap)
                        {
                            pred.m_ranges.push_back ({ val, val, isQt });
                        }
                        else
                        {
                            pred.m_rejected.push_back ({ trimmedBegin, trimmedEnd });
                        }
                    }
                    else
                    {
                        pred.m_rejected.push_back ({ trimmedBegin, trimmedEnd });
                    }
                }
            }

            tokStart = cursor + 1;
        }

        cursor++;
    }

    // Only a literally empty / whitespace-only expression matches
    // everything. An expression with tokens, even none of them taken,
    // does NOT match everything.
    pred.m_matchAll = !sawAnyToken;

    return pred;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Matches
//
//  Whole-value match path. Used by the sector filter and by the
//  track filter when the user is not in raw-quarter-track mode and
//  the predicate ranges are whole-track. Quarter-track ranges
//  (entered as 17.25 etc.) are skipped here; use
//  MatchesQuarterTrack for those.
//
////////////////////////////////////////////////////////////////////////////////

bool TrackSectorPredicate::Matches (int value) const noexcept
{
    size_t  i       = 0;
    bool    matched = false;



    if (m_matchAll)
    {
        matched = true;
    }

    for (i = 0; !matched && i < m_ranges.size(); i++)
    {
        const Range & r = m_ranges[i];

        if (!r.isQt && value >= r.lo && value <= r.hi)
        {
            matched = true;
        }
    }

    return matched;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MatchesQuarterTrack
//
//  Quarter-track match path. A predicate Range with isQt=true
//  compares directly against `qt`; a whole-track Range matches when
//  qt's whole-track index falls within [lo, hi]. The latter is what
//  lets `17` match any quarter-track on track 17 (qt 68..71).
//
////////////////////////////////////////////////////////////////////////////////

bool TrackSectorPredicate::MatchesQuarterTrack (int qt) const noexcept
{
    size_t  i        = 0;
    int     trackIdx = 0;
    bool    matched  = false;



    if (m_matchAll)
    {
        matched = true;
    }

    trackIdx = qt / kQuarterTracksPerTrack;

    for (i = 0; !matched && i < m_ranges.size(); i++)
    {
        const Range & r = m_ranges[i];

        if (r.isQt)
        {
            if (qt >= r.lo && qt <= r.hi)
            {
                matched = true;
            }
        }
        else
        {
            if (trackIdx >= r.lo && trackIdx <= r.hi)
            {
                matched = true;
            }
        }
    }

    return matched;
}
