#include "Pch.h"

#include "CassoExplorer/Model/UltimaEntryEdit.h"
#include "CassoExplorer/Model/UltimaInventory.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaInventory::GetKinds
//
////////////////////////////////////////////////////////////////////////////////

const std::vector<UltimaInventory::Kind> & UltimaInventory::GetKinds()
{
    using Id = UltimaField::Id;

    static const std::vector<Kind>  s_kKinds =
    {
        { L"Weapons",           { Id::Weapon } },
        { L"Armor",             { Id::Armor } },
        { L"Rings and amulets", { Id::Jewelry } },
        { L"Spells",            { Id::Spell } },
        { L"Reagents",          { Id::Reagent } },
        { L"Mixtures",          { Id::Mixture } },
        { L"Scrolls",           { Id::Scroll } },
        { L"Potions",           { Id::Potion } },
        { L"Items",             { Id::Torch, Id::Gem, Id::Key, Id::Powder, Id::Tool, Id::Item } },
        { L"Special items",     { Id::SpecialItem } },
    };



    return s_kKinds;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaInventory::IsItem
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaInventory::IsItem (const UltimaField & field)
{
    return !IsSupply (field) && std::ranges::any_of (GetKinds(), [&field] (const Kind & kind) { return std::ranges::contains (kind.ids, field.id); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaInventory::IsSupply
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaInventory::IsSupply (const UltimaField & field)
{
    using Id = UltimaField::Id;

    constexpr Id  kSupplies[] = { Id::Food, Id::Gold, Id::Torch, Id::Gem, Id::Key, Id::Sextant };



    return field.scope == UltimaField::Scope::Party && std::ranges::contains (kSupplies, field.id);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaInventory::Matches
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaInventory::Matches (const std::wstring & text, const std::wstring & filter)
{
    auto  isSame = [] (wchar_t a, wchar_t b) { return towlower (a) == towlower (b); };



    return filter.empty() || !std::ranges::search (text, filter, isSame).empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaInventory::GetRows
//
////////////////////////////////////////////////////////////////////////////////

std::vector<UltimaItemRow> UltimaInventory::GetRows (std::span<const UltimaField> fields, const GetCountFn & getCount, const std::wstring & filter)
{
    std::vector<UltimaItemRow>  rows;



    for (const Kind & kind : GetKinds())
    {
        size_t  headingAt = rows.size();

        for (const UltimaField & field : fields)
        {
            std::wstring  count;

            if (!std::ranges::contains (kind.ids, field.id) || !Matches (field.label, filter))
            {
                continue;
            }

            count = getCount (field);
            rows.push_back ({ field.label, count, field, count == L"0" });
        }

        if (rows.size() > headingAt)
        {
            rows.insert (rows.begin() + (ptrdiff_t) headingAt, UltimaItemRow { kind.heading });
        }
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaInventory::GetCarriedRows
//
////////////////////////////////////////////////////////////////////////////////

std::vector<UltimaItemRow> UltimaInventory::GetCarriedRows (const UltimaEntryEdit & edit)
{
    std::vector<UltimaField>  carried;
    auto                      getCount = [&edit] (const UltimaField & field) { return edit.Find (field.id, field.index)->GetNumberText(); };



    for (const UltimaField & field : edit.GetFields())
    {
        if (IsItem (field) && edit.Find (field.id, field.index)->IsListed())
        {
            carried.push_back (field);
        }
    }

    return GetRows (carried, getCount, L"");
}
