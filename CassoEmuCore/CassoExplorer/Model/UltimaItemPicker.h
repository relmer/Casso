#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/UltimaInventory.h"

class UltimaEditSession;





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaItemPicker
//
//  Every item of a game with its count, for the dialog that adds items. The
//  counts are written into the session's entry by Apply only.
//
////////////////////////////////////////////////////////////////////////////////

class UltimaItemPicker
{
public:
    UltimaItemPicker (const UltimaEditSession & session, size_t entry);

    std::vector<UltimaItemRow>  GetRows     (const std::wstring & filter) const;
    void                        SetCount    (const UltimaField & field, const std::wstring & text);

    //  Empty when every count is valid.
    std::wstring                GetMessage  () const;
    bool                        CanApply    () const;
    void                        Apply       (UltimaEditSession & session) const;

private:
    struct Item
    {
        UltimaField   field;
        std::wstring  original;
        std::wstring  text;
    };

    static bool  IsValid (const Item & item);

    size_t             m_entry = 0;
    std::vector<Item>  m_items;
};
