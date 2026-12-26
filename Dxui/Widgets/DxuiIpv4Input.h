#pragma once

#include "Pch.h"
#include "Widgets/DxuiTextInput.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiIpv4Input
//
//  A text field for an IPv4 address, with a mask. The text is empty, or four
//  octets with three periods between them, where any octet can be empty: an
//  address typed as far as 192.168 is "192.168..", drawn as 192.168.___.___.
//
//  In addition to DxuiTextInput's keys:
//      Digits     -> up to three an octet. One that makes an octet over 255 is
//                    ignored. The third moves to the next octet.
//      Period     -> moves to the next octet and selects it. Ignored in an
//                    empty octet, and right after a third digit has moved.
//      Insert     -> switches between insert and overstrike, which replaces
//                    the digit at the caret. Leaving the field restores insert.
//      Paste      -> a whole address replaces the text. A port after it goes to
//                    SetOnPortPasted. Part of an address goes in at the caret,
//                    and text with anything else in it is ignored.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiIpv4Input : public DxuiTextInput
{
public:
    DxuiIpv4Input() { SetPlaceholder (L"___.___.___.___"); }

    using DxuiTextInput::OnKey;

    //  Text that isn't an IPv4 address or the start of one empties the field.
    void  SetText        (const std::wstring & text) override;
    void  PasteText      (std::wstring ins) override;
    bool  OnChar         (wchar_t ch) override;
    void  OnFocusChanged (bool focused) override;
    bool  IsOverstrike   () const override { return m_overstrike; }

    //  Called with the port of an address pasted with one, after the change.
    void  SetOnPortPasted (ChangeFn fn) { m_onPortPasted = std::move (fn); }

    //  Whether every octet has a number.
    bool  IsComplete () const;

protected:
    bool          OnKeyWithModifiers (WPARAM vk, bool shift, bool ctrl, bool alt) override;
    void          DeleteSelection    () override;
    std::wstring  GetDisplayText     () const override;
    size_t        GetDisplayIndex    (size_t index) const override;

private:
    static bool  IsOctet     (const std::wstring & digits);
    static bool  TryParse    (const std::wstring & text, std::wstring & outText);
    static void  StripZeros  (std::wstring & digits);
    size_t       GetOctet    (size_t index, size_t & outEnd) const;
    bool         IsEmptyAt   (size_t index) const;
    void         SelectOctet (size_t start);
    void         EraseDigits (size_t start, size_t end);
    void         DeleteDigit (bool forward);
    bool         TypeChar    (wchar_t ch);
    bool         TypeDigit   (wchar_t ch);
    bool         TypePeriod  ();
    bool         TypeAll     (const std::wstring & text, EditKind kind);

    ChangeFn  m_onPortPasted;
    bool      m_overstrike   = false;
    size_t    m_skipPeriodAt = std::wstring::npos;   // the caret after a third digit moved it
};
