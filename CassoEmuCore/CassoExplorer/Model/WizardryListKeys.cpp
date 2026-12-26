#include "Pch.h"

#include "CassoExplorer/Model/WizardryListKeys.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryListKeys::IsMoveKey
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryListKeys::IsMoveKey (WPARAM vk)
{
    return vk == VK_UP || vk == VK_DOWN || vk == VK_HOME || vk == VK_END || vk == VK_PRIOR || vk == VK_NEXT;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryListKeys::FindItem
//
//  The first item row at `from` or past it in the step's direction, or -1.
//
////////////////////////////////////////////////////////////////////////////////

int WizardryListKeys::FindItem (const std::vector<bool> & isItem, int from, int step)
{
    int  count = (int) isItem.size();



    for (int row = from; row >= 0 && row < count; row += step)
    {
        if (isItem[(size_t) row])
        {
            return row;
        }
    }

    return -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryListKeys::GetTargetRow
//
//  A page key goes that many rows on, then to the nearest item in the key's
//  direction, or back the other way when that direction has no item.
//
////////////////////////////////////////////////////////////////////////////////

int WizardryListKeys::GetTargetRow (const std::vector<bool> & isItem, int current, WPARAM vk, int pageRows)
{
    int  count = (int) isItem.size();
    int  first = FindItem (isItem, 0, 1);
    int  last  = FindItem (isItem, count - 1, -1);
    int  page  = (std::max) (1, pageRows);
    int  step  = (vk == VK_UP || vk == VK_PRIOR) ? -1 : 1;
    int  from  = current;
    int  found = -1;



    if (first < 0 || !IsMoveKey (vk))
    {
        return -1;
    }

    if (vk == VK_HOME)
    {
        return first;
    }

    if (vk == VK_END)
    {
        return last;
    }

    if (current < 0 || current >= count)
    {
        return (step < 0) ? last : first;
    }

    from  = (vk == VK_PRIOR || vk == VK_NEXT) ? std::clamp (current + step * page, 0, count - 1) : current + step;
    found = FindItem (isItem, from, step);

    if (found < 0 && from != current + step)
    {
        found = FindItem (isItem, from, -step);
    }

    return (found < 0) ? current : found;
}





