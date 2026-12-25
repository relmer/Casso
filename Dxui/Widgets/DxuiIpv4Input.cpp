#include "Pch.h"

#include "DxuiIpv4Input.h"





static constexpr size_t           s_kOctets     = 4;
static constexpr size_t           s_kDigits     = 3;
static constexpr int              s_kMaxOctet   = 255;
static constexpr int              s_kMaxPort    = 65535;
static constexpr size_t           s_kPortDigits = 5;
static constexpr const wchar_t  * s_kpszDigits  = L"0123456789";
static constexpr const wchar_t  * s_kpszEmpty   = L"...";





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiIpv4Input::IsOctet
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiIpv4Input::IsOctet (const std::wstring & digits)
{
    return !digits.empty()
        && digits.size() <= s_kDigits
        && digits.find_first_not_of (s_kpszDigits) == std::wstring::npos
        && (digits.size() == 1 || digits.front() != L'0')
        && _wtoi (digits.c_str()) <= s_kMaxOctet;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiIpv4Input::StripZeros
//
////////////////////////////////////////////////////////////////////////////////

void DxuiIpv4Input::StripZeros (std::wstring & digits)
{
    while (digits.size() > 1 && digits.front() == L'0')
    {
        digits.erase (0, 1);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiIpv4Input::TryParse
//
//  Up to four octets, any of them empty, with leading zeros removed. The
//  result has all three periods, or is empty when no octet has a digit.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiIpv4Input::TryParse (const std::wstring & text, std::wstring & outText)
{
    size_t        periods = (size_t) std::count (text.begin(), text.end(), L'.');
    bool          isValid = periods < s_kOctets;
    size_t        start   = 0;
    size_t        end     = 0;
    std::wstring  octet;



    outText.clear();

    for (size_t i = 0; i < s_kOctets && isValid; i++)
    {
        end   = (std::min) (text.find (L'.', start), text.size());
        octet = text.substr (start, end - start);
        start = (std::min) (end + 1, text.size());

        StripZeros (octet);

        isValid  = octet.empty() || IsOctet (octet);
        outText += ((i > 0) ? L"." : L"") + octet;
    }

    if (!isValid || outText == s_kpszEmpty)
    {
        outText.clear();
    }

    return isValid;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiIpv4Input::GetOctet
//
//  The start and end of the octet at an index in the text.
//
////////////////////////////////////////////////////////////////////////////////

size_t DxuiIpv4Input::GetOctet (size_t index, size_t & outEnd) const
{
    size_t  start = index;



    while (start > 0 && m_text[start - 1] != L'.')
    {
        start--;
    }

    outEnd = (std::min) (m_text.find (L'.', index), m_text.size());

    return start;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiIpv4Input::IsEmptyAt
//
//  Whether an empty octet starts at an index in the text.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiIpv4Input::IsEmptyAt (size_t index) const
{
    return (index == 0 || m_text[index - 1] == L'.')
        && (index == m_text.size() || m_text[index] == L'.');
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiIpv4Input::IsComplete
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiIpv4Input::IsComplete() const
{
    bool  isComplete = !m_text.empty();



    for (size_t i = 0; i <= m_text.size(); i++)
    {
        isComplete = isComplete && !IsEmptyAt (i);
    }

    return isComplete;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiIpv4Input::GetDisplayText
//
//  An empty octet is drawn as three underscores.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiIpv4Input::GetDisplayText() const
{
    std::wstring  shown;



    for (size_t i = 0; i <= m_text.size() && !m_text.empty(); i++)
    {
        shown.append (IsEmptyAt (i) ? s_kDigits : 0, L'_');
        shown.append (m_text, i, 1);
    }

    return shown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiIpv4Input::GetDisplayIndex
//
////////////////////////////////////////////////////////////////////////////////

size_t DxuiIpv4Input::GetDisplayIndex (size_t index) const
{
    size_t  shown = index;



    for (size_t i = 0; i < index; i++)
    {
        shown += IsEmptyAt (i) ? s_kDigits : 0;
    }

    return shown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiIpv4Input::SelectOctet
//
////////////////////////////////////////////////////////////////////////////////

void DxuiIpv4Input::SelectOctet (size_t start)
{
    m_anchor = GetOctet (start, m_caret);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiIpv4Input::EraseDigits
//
//  Removes the digits in a range, but not its periods, and moves the caret
//  to the start of the range. Text with no digits becomes empty.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiIpv4Input::EraseDigits (size_t start, size_t end)
{
    std::wstring  range   = m_text.substr (start, end - start);
    std::wstring  text;
    bool          isValid = false;



    std::erase_if (range, [] (wchar_t ch) { return ch != L'.'; });
    m_text.replace (start, end - start, range);

    //  The digits left can start with a zero.
    isValid = TryParse (m_text, text);
    IGNORE_RETURN_VALUE (isValid, true);

    m_text   = text;
    m_caret  = (std::min) (start, m_text.size());
    m_anchor = m_caret;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiIpv4Input::DeleteSelection
//
////////////////////////////////////////////////////////////////////////////////

void DxuiIpv4Input::DeleteSelection()
{
    EraseDigits (GetSelectionStart(), GetSelectionEnd());
    FireChange();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiIpv4Input::DeleteDigit
//
//  Backspace or Delete with nothing selected. Beside a period, the caret
//  moves past it and the digit beyond it is removed.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiIpv4Input::DeleteDigit (bool forward)
{
    size_t  at    = m_caret;
    size_t  digit = 0;



    if (forward)
    {
        at    += (at < m_text.size() && m_text[at] == L'.') ? 1 : 0;
        digit  = at;
    }
    else
    {
        at    -= (at > 0 && m_text[at - 1] == L'.') ? 1 : 0;
        digit  = at - 1;     // past the end of the text when at is 0
    }

    if (digit < m_text.size() && m_text[digit] != L'.')
    {
        RecordEdit (EditKind::Deleting);
        EraseDigits (digit, digit + 1);
        FireChange();
    }
    else
    {
        m_caret  = at;
        m_anchor = at;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiIpv4Input::TypePeriod
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiIpv4Input::TypePeriod()
{
    size_t  skipAt  = std::exchange (m_skipPeriodAt, std::wstring::npos);
    size_t  end     = 0;
    size_t  start   = GetOctet (m_caret, end);
    bool    isMoved = end > start && end < m_text.size() && GetSelectionStart() >= start && GetSelectionEnd() <= end;



    if (m_caret == skipAt)
    {
        return true;
    }

    if (isMoved)
    {
        SelectOctet (end + 1);
    }

    return isMoved;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiIpv4Input::TypeDigit
//
//  At the end of a full octet, the digit goes in the next one, if that is
//  empty or is being overstruck. In overstrike, digits after the caret that
//  would make the octet more than 255 are dropped, so 200 can be typed over 192.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiIpv4Input::TypeDigit (wchar_t ch)
{
    size_t        from  = GetSelectionStart();
    size_t        start = 0;
    size_t        end   = 0;
    std::wstring  octet;
    std::wstring  rest;



    m_skipPeriodAt = std::wstring::npos;

    EraseDigits (from, GetSelectionEnd());

    if (m_text.empty())
    {
        m_text  = s_kpszEmpty;
        m_caret = from;
    }

    start = GetOctet (m_caret, end);

    if (m_caret == end && end - start == s_kDigits && end < m_text.size() && (m_overstrike || IsEmptyAt (end + 1)))
    {
        m_caret = end + 1;
        start   = GetOctet (m_caret, end);
    }

    octet = m_text.substr (start, m_caret - start) + ch;
    rest  = m_text.substr (m_caret, end - m_caret);

    StripZeros (octet);

    if (m_overstrike && !rest.empty())
    {
        rest.erase (0, 1);

        while (!rest.empty() && !IsOctet (octet + rest))
        {
            rest.pop_back();
        }
    }

    if (!IsOctet (octet + rest))
    {
        return false;
    }

    m_text.replace (start, end - start, octet + rest);
    m_caret  = start + octet.size();
    m_anchor = m_caret;

    if (octet.size() == s_kDigits && m_caret < m_text.size())
    {
        SelectOctet (m_caret + 1);
        m_skipPeriodAt = m_caret;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiIpv4Input::TypeChar
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiIpv4Input::TypeChar (wchar_t ch)
{
    return (ch == L'.')                ? TypePeriod()
         : (ch >= L'0' && ch <= L'9')  ? TypeDigit (ch)
                                       : false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiIpv4Input::TypeAll
//
//  Types every character as one edit. If any of them is invalid, the text
//  doesn't change.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiIpv4Input::TypeAll (const std::wstring & text, EditKind kind)
{
    EditState  before  = { m_text, m_anchor, m_caret };
    EditState  after;
    bool       isTyped = std::all_of (text.begin(), text.end(), [this] (wchar_t ch) { return TypeChar (ch); });



    after    = { m_text, m_anchor, m_caret };
    m_text   = before.text;
    m_anchor = before.anchor;
    m_caret  = before.caret;

    if (!isTyped)
    {
        return false;
    }

    if (after.text != before.text)
    {
        RecordEdit (kind);
    }

    m_text   = after.text;
    m_anchor = after.anchor;
    m_caret  = after.caret;

    if (after.text != before.text)
    {
        FireChange();
    }

    //  A period between digits doesn't end a run of typing.
    m_runCaret = m_caret;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiIpv4Input::SetText
//
////////////////////////////////////////////////////////////////////////////////

void DxuiIpv4Input::SetText (const std::wstring & text)
{
    std::wstring  parsed;
    bool          isValid = TryParse (text, parsed);



    IGNORE_RETURN_VALUE (isValid, true);
    DxuiTextInput::SetText (parsed);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiIpv4Input::PasteText
//
////////////////////////////////////////////////////////////////////////////////

void DxuiIpv4Input::PasteText (std::wstring ins)
{
    constexpr const wchar_t  * kpszSpace = L" \t\r\n";
    size_t                     first     = (std::min) (ins.find_first_not_of (kpszSpace), ins.size());
    size_t                     colon     = 0;
    bool                       hasPort   = false;
    bool                       isPort    = false;
    std::wstring               port;
    std::wstring               parsed;



    ins     = ins.substr (first, ins.find_last_not_of (kpszSpace) + 1 - first);
    colon   = (std::min) (ins.find (L':'), ins.size());
    hasPort = colon < ins.size();

    if (hasPort)
    {
        port = ins.substr (colon + 1);
        ins.resize (colon);
    }

    isPort = !port.empty() && port.size() <= s_kPortDigits && port.find_first_not_of (s_kpszDigits) == std::wstring::npos
          && _wtoi (port.c_str()) >= 1 && _wtoi (port.c_str()) <= s_kMaxPort;

    if (hasPort && !isPort)
    {
        return;
    }

    if (std::count (ins.begin(), ins.end(), L'.') == (ptrdiff_t) s_kOctets - 1 && TryParse (ins, parsed) && !parsed.empty())
    {
        RecordEdit (EditKind::Other);
        m_text   = parsed;
        m_caret  = m_text.size();
        m_anchor = m_caret;
        FireChange();

        if (hasPort && m_onPortPasted)
        {
            m_onPortPasted (port);
        }
    }
    else if (!hasPort)
    {
        TypeAll (ins, EditKind::Other);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiIpv4Input::OnChar
//
//  Returns true for an invalid character too, so it isn't passed to the
//  containing control.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiIpv4Input::OnChar (wchar_t ch)
{
    bool  isTypable = IsFocused() && IsEnabled() && ch >= L' ' && ch != 0x7F;



    if (isTypable && TypeAll (std::wstring (1, ch), (m_caret == m_anchor) ? EditKind::Typing : EditKind::Other))
    {
        ResetBlink();
    }

    return isTypable;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiIpv4Input::OnKeyWithModifiers
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiIpv4Input::OnKeyWithModifiers (WPARAM vk, bool shift, bool ctrl, bool alt)
{
    bool  isActive = IsFocused() && IsEnabled();
    bool  isPlain  = !shift && !ctrl && !alt;
    bool  isDelete = vk == VK_BACK || (vk == VK_DELETE && !shift);
    bool  handled  = isActive && ((vk == VK_INSERT && isPlain) || (isDelete && m_caret == m_anchor));



    if (!handled)
    {
        return DxuiTextInput::OnKeyWithModifiers (vk, shift, ctrl, alt);
    }

    if (vk == VK_INSERT)
    {
        m_overstrike = !m_overstrike;
    }
    else
    {
        DeleteDigit (vk == VK_DELETE);
    }

    ResetBlink();

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiIpv4Input::OnFocusChanged
//
////////////////////////////////////////////////////////////////////////////////

void DxuiIpv4Input::OnFocusChanged (bool focused)
{
    m_overstrike = m_overstrike && focused;

    DxuiTextInput::OnFocusChanged (focused);
}
