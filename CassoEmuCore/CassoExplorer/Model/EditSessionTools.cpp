#include "Pch.h"

#include "CassoExplorer/Model/EditSessionTools.h"
#include "Core/NumberFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  EditSessionTools::TryParseNumber
//
//  Digits, with the thousands separators of the user's locale.
//
////////////////////////////////////////////////////////////////////////////////

bool EditSessionTools::TryParseNumber (const std::wstring & text, uint64_t & outValue)
{
    constexpr uint64_t  kBase  = 10;
    std::wstring        digits = NumberFormat::RemoveThousandsSeparators (text);
    uint64_t            value  = 0;



    while (!digits.empty() && iswspace (digits.back()))
    {
        digits.pop_back();
    }

    while (!digits.empty() && iswspace (digits.front()))
    {
        digits.erase (digits.begin());
    }

    if (digits.empty() || digits.size() > std::numeric_limits<uint64_t>::digits10)
    {
        return false;
    }

    for (wchar_t ch : digits)
    {
        if (ch < L'0' || ch > L'9')
        {
            return false;
        }

        value = value * kBase + (uint64_t) (ch - L'0');
    }

    outValue = value;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EditSessionTools::WriteFile
//
//  Nothing is written when the file on the disk isn't the file read when
//  the editor opened.
//
////////////////////////////////////////////////////////////////////////////////

IRosterWriteTarget::Outcome EditSessionTools::WriteFile (IRosterWriteTarget & target, std::span<const Byte> before, std::span<const Byte> after, const std::wstring & fileName)
{
    IRosterWriteTarget::Outcome  outcome;



    if (!target.IsSameFile (before))
    {
        outcome.message = std::format (L"{} changed on the disk since the editor opened. Nothing was written.", fileName);
        return outcome;
    }

    outcome = target.Write (after);

    if (!outcome.succeeded)
    {
        outcome.message = (outcome.message.empty() ? std::wstring() : outcome.message + L"\n\n") + L"The disk wasn't changed.";
    }

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EditSessionTools::GetEditBlockReason
//
////////////////////////////////////////////////////////////////////////////////

std::wstring EditSessionTools::GetEditBlockReason (bool isImage, bool isWriteProtected, bool isLink, int characterCount, bool isSlots, bool canWrite)
{
    if (!isImage || isLink)
    {
        return L"Characters can be edited only on a disk image.";
    }

    if (isWriteProtected)
    {
        return L"The disk is write-protected.";
    }

    if (!canWrite)
    {
        return L"The disk image can't be written.";
    }

    if (characterCount <= 0)
    {
        return isSlots ? L"The disk has no saved games." : L"The disk has no characters.";
    }

    return std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EditSessionTools::GetDiscardQuestion
//
//  The plural is the noun with an s.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring EditSessionTools::GetDiscardQuestion (int changed, const std::wstring & noun)
{
    if (changed == 0)
    {
        return std::wstring();
    }

    return std::format (L"Discard changes to {} {}{}?", changed, noun, (changed == 1) ? L"" : L"s");
}





