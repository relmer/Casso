#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/UltimaFields.h"

class UltimaEntryEdit;





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaItemRow
//
//  A row of a list of items: a heading, or an item and its count.
//
////////////////////////////////////////////////////////////////////////////////

struct UltimaItemRow
{
    std::wstring                 text;
    std::wstring                 count;                 // as edited
    std::optional<UltimaField>   field;                 // empty for a heading
    bool                         isMuted = false;       // a count of 0
};





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaInventory
//
//  The rows of the editor's lists of items, by kind.
//
////////////////////////////////////////////////////////////////////////////////

class UltimaInventory
{
public:
    using GetCountFn = std::function<std::wstring (const UltimaField &)>;

    static bool                        IsItem         (const UltimaField & field);

    //  A party's food, gold, torches, gems, keys, and sextants, which have
    //  number edits outside of the list.
    static bool                        IsSupply       (const UltimaField & field);

    //  The items the character or the party has, and those whose count was
    //  lowered to 0 in the editor.
    static std::vector<UltimaItemRow>  GetCarriedRows (const UltimaEntryEdit & edit);

    //  Each item whose text contains the filter, in any case. A kind with no
    //  items has no heading.
    static std::vector<UltimaItemRow>  GetRows        (std::span<const UltimaField> fields, const GetCountFn & getCount, const std::wstring & filter);

private:
    struct Kind
    {
        const wchar_t                  * heading;
        std::vector<UltimaField::Id>     ids;
    };

    static const std::vector<Kind>  & GetKinds ();
    static bool                       Matches  (const std::wstring & text, const std::wstring & filter);
};
