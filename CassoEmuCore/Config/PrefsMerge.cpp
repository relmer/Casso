#include "Pch.h"

#include "Config/PrefsMerge.h"
#include "Config/UserConfigStore.h"





// Keys whose values only make sense together. A change to one key of a group
// writes the whole group, so a window never gets its position from one Casso
// and its size from another.
static const std::vector<std::vector<std::string>>  s_kKeyGroups =
{
    { "x", "y", "w", "h", "maximized" },
    { "recentDisks", "recentDiskLoadedAt" },
    { "settingsWidthDip", "settingsHeightDip" },
};





////////////////////////////////////////////////////////////////////////////////
//
//  PrefsMerge::FindValue
//
////////////////////////////////////////////////////////////////////////////////

const JsonValue * PrefsMerge::FindValue (const JsonValue & obj, const std::string & key)
{
    const JsonValue  * found = nullptr;



    if (obj.GetType() == JsonType::Object)
    {
        for (const auto & entry : obj.GetObjectEntries())
        {
            if (entry.first == key)
            {
                found = &entry.second;
                break;
            }
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrefsMerge::HasChanged
//
//  A key added, removed, or set to another value since `base`.
//
////////////////////////////////////////////////////////////////////////////////

bool PrefsMerge::HasChanged (
    const JsonValue   & base,
    const JsonValue   & mine,
    const std::string & key)
{
    const JsonValue  * before = FindValue (base, key);
    const JsonValue  * after  = FindValue (mine, key);
    bool               isSame = false;



    if (before == nullptr || after == nullptr)
    {
        isSame = before == after;
    }
    else
    {
        isSame = UserConfigStore::AreJsonEqual (*before, *after);
    }

    return !isSame;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrefsMerge::HasGroupChanged
//
//  Whether `key` is in a group with a changed key.
//
////////////////////////////////////////////////////////////////////////////////

bool PrefsMerge::HasGroupChanged (
    const JsonValue   & base,
    const JsonValue   & mine,
    const std::string & key)
{
    bool  hasChanged = false;



    for (const auto & group : s_kKeyGroups)
    {
        if (std::find (group.begin(), group.end(), key) != group.end())
        {
            hasChanged = std::any_of (group.begin(), group.end(),
                                      [&] (const std::string & member) { return HasChanged (base, mine, member); });
            break;
        }
    }

    return hasChanged;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrefsMerge::ApplyChanges
//
//  Objects merge key by key. An array or a scalar is replaced whole. The keys
//  come out in the order of `mine`, then the keys only `theirs` has.
//
////////////////////////////////////////////////////////////////////////////////

JsonValue PrefsMerge::ApplyChanges (
    const JsonValue & base,
    const JsonValue & mine,
    const JsonValue & theirs)
{
    std::vector<std::pair<std::string, JsonValue>>  merged;



    for (const auto & [key, value] : mine.GetObjectEntries())
    {
        const JsonValue  * before    = FindValue (base, key);
        const JsonValue  * onDisk    = FindValue (theirs, key);
        bool               isGrouped = HasGroupChanged (base, mine, key);
        bool               isNested  = value.GetType() == JsonType::Object && onDisk != nullptr && onDisk->GetType() == JsonType::Object;


        if (isGrouped)
        {
            merged.emplace_back (key, value);
        }
        else if (HasChanged (base, mine, key))
        {
            merged.emplace_back (key, isNested ? ApplyChanges (before != nullptr ? *before : JsonValue(), value, *onDisk) : value);
        }
        else if (onDisk != nullptr)
        {
            merged.emplace_back (key, *onDisk);
        }
    }

    if (theirs.GetType() == JsonType::Object)
    {
        for (const auto & [key, value] : theirs.GetObjectEntries())
        {
            bool  isRemoved = HasChanged (base, mine, key) || HasGroupChanged (base, mine, key);


            if (FindValue (mine, key) == nullptr && !isRemoved)
            {
                merged.emplace_back (key, value);
            }
        }
    }

    return JsonValue (std::move (merged));
}
