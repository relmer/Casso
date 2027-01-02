#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/IRosterWriteTarget.h"





////////////////////////////////////////////////////////////////////////////////
//
//  EditSessionTools
//
//  The parts of an edit session that are the same for every game's
//  characters: parsing a number field, writing the file, and the texts that
//  don't depend on the game.
//
////////////////////////////////////////////////////////////////////////////////

class EditSessionTools
{
public:
    //  Digits, with the thousands separators of the user's locale.
    static bool                         TryParseNumber     (const std::wstring & text, uint64_t & outValue);

    //  Writes `after` over `before`, the file as read. Nothing is written when
    //  the file on the disk isn't `before`.
    static IRosterWriteTarget::Outcome  WriteFile          (IRosterWriteTarget & target, std::span<const Byte> before, std::span<const Byte> after, const std::wstring & fileName);

    //  Why the editor can't open on the file, or empty when it can. The count
    //  is of saved games when `isSlots` is set, and `canWrite` is false for an
    //  image in a format that can't be written.
    static std::wstring                 GetEditBlockReason (bool isImage, bool isWriteProtected, bool isLink, int characterCount, bool isSlots = false, bool canWrite = true);

    //  The message box text before changes are discarded, empty when nothing
    //  changed. `noun` is the singular of what was changed.
    static std::wstring                 GetDiscardQuestion (int changed, const std::wstring & noun);
};
