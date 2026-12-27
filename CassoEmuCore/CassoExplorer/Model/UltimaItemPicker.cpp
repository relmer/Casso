#include "Pch.h"

#include "CassoExplorer/Model/EditSessionTools.h"
#include "CassoExplorer/Model/UltimaEditSession.h"
#include "CassoExplorer/Model/UltimaItemPicker.h"
#include "Core/NumberFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaItemPicker::UltimaItemPicker
//
////////////////////////////////////////////////////////////////////////////////

UltimaItemPicker::UltimaItemPicker (const UltimaEditSession & session, size_t entry) :
    m_entry (entry)
{
    for (const UltimaField & field : session.GetFields (entry))
    {
        std::wstring  text = session.GetNumberText (entry, field.id, field.index);

        if (UltimaInventory::IsItem (field))
        {
            m_items.push_back ({ field, text, text });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaItemPicker::GetRows
//
////////////////////////////////////////////////////////////////////////////////

std::vector<UltimaItemRow> UltimaItemPicker::GetRows (const std::wstring & filter) const
{
    std::vector<UltimaField>  fields;
    auto                      getCount = [this] (const UltimaField & field) { return std::ranges::find_if (m_items, [&field] (const Item & item) { return item.field.id == field.id && item.field.index == field.index; })->text; };



    for (const Item & item : m_items)
    {
        fields.push_back (item.field);
    }

    return UltimaInventory::GetRows (fields, getCount, filter);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaItemPicker::SetCount
//
////////////////////////////////////////////////////////////////////////////////

void UltimaItemPicker::SetCount (const UltimaField & field, const std::wstring & text)
{
    auto  found = std::ranges::find_if (m_items, [&field] (const Item & item) { return item.field.id == field.id && item.field.index == field.index; });



    if (found != m_items.end())
    {
        found->text = NumberFormat::RemoveThousandsSeparators (text);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaItemPicker::IsValid
//
//  A count that wasn't edited is valid.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaItemPicker::IsValid (const Item & item)
{
    uint64_t  value    = 0;
    bool      isNumber = EditSessionTools::TryParseNumber (item.text, value);



    return item.text == item.original || (isNumber && value >= (uint64_t) item.field.least && value <= (uint64_t) item.field.most);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaItemPicker::GetMessage
//
//  For the first count that isn't valid.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UltimaItemPicker::GetMessage() const
{
    auto  found = std::ranges::find_if_not (m_items, IsValid);



    return found == m_items.end() ? std::wstring() : std::format (L"{}: enter a count from {} to {}.", found->field.label, NumberFormat::FormatInteger (found->field.least), NumberFormat::FormatInteger (found->field.most));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaItemPicker::CanApply
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaItemPicker::CanApply() const
{
    bool  isChanged = std::ranges::any_of (m_items, [] (const Item & item) { return item.text != item.original; });



    return isChanged && std::ranges::all_of (m_items, IsValid);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaItemPicker::Apply
//
////////////////////////////////////////////////////////////////////////////////

void UltimaItemPicker::Apply (UltimaEditSession & session) const
{
    for (const Item & item : m_items)
    {
        if (item.text != item.original)
        {
            session.SetNumber (m_entry, item.field, item.text);
            session.RemoveEmptyEquipment (m_entry, item.field);
        }
    }
}
