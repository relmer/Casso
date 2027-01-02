#pragma once

#include "Pch.h"

#include "CassoExplorer/AppleFilePropertiesDialog.h"
#include "CassoExplorer/CharacterPanel.h"

class UltimaItemList;





////////////////////////////////////////////////////////////////////////////////
//
//  IUltimaPage
//
//  What is at the right of the list in the Ultima editor: a character, or the
//  party.
//
////////////////////////////////////////////////////////////////////////////////

class IUltimaPage
{
public:
    virtual ~IUltimaPage() = default;

    //  The page's parts, without the list of characters.
    virtual CharacterPanel::Parts                            GetParts      () = 0;
    virtual void                                             Load          (size_t entry) = 0;

    //  The labels of the invalid fields in the error color, the header, and
    //  the note with the messages and the warnings.
    virtual void                                             Refresh       () = 0;

    virtual std::vector<IDxuiControl *>                      GetTabOrder   () = 0;
    virtual std::vector<std::pair<WPARAM, IDxuiControl *>>   GetAccessKeys () = 0;

    //  The keys that focus the first control of a group.
    virtual std::vector<std::pair<WPARAM, IDxuiControl *>>   GetGroupKeys  () = 0;

    //  Null when the page has no list of items.
    virtual UltimaItemList                                 * GetItemList   () = 0;

    //  The tip for the point, and the bounds it is about.
    virtual bool                                             TryGetTip     (POINT point, RECT & outBounds, std::wstring & outText) const = 0;
};
