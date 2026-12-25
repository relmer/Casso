#include "Pch.h"

#include "Config/TemporaryPrefs.h"

#include "Config/UserConfigStore.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryPrefs::Start
//
//  A second temporary machine starts from what the file has, without the
//  changes from the first one.
//
////////////////////////////////////////////////////////////////////////////////

void TemporaryPrefs::Start (const GlobalUserPrefs & prefs)
{
    m_before = std::make_unique<GlobalUserPrefs> (Remove (prefs));
    m_atStop.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryPrefs::Stop
//
////////////////////////////////////////////////////////////////////////////////

void TemporaryPrefs::Stop (const GlobalUserPrefs & prefs)
{
    m_atStop = std::make_unique<GlobalUserPrefs> (prefs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryPrefs::Remove
//
//  The last machine selected is always the current one, since the user opened
//  it after Stop.
//
////////////////////////////////////////////////////////////////////////////////

GlobalUserPrefs TemporaryPrefs::Remove (const GlobalUserPrefs & prefs)
{
    HRESULT          hr      = S_OK;
    GlobalUserPrefs  merged;
    JsonValue        before;



    if (m_before == nullptr || m_atStop == nullptr)
    {
        return prefs;
    }

    before = m_before->ToJson();

    hr = merged.FromJson (MergeObject (&before, m_atStop->ToJson(), prefs.ToJson()));

    if (FAILED (hr))
    {
        merged = *m_before;
    }

    MergeRecentDisks (prefs, merged);

    merged.lastSelectedMachine    = prefs.lastSelectedMachine;
    merged.window.touched         = prefs.window.touched;
    merged.window.touchedDebugger = prefs.window.touchedDebugger;

    RemoveTouched (prefs.window.placements,         merged.window.placements,         merged.window.touched);
    RemoveTouched (prefs.window.debuggerPlacements, merged.window.debuggerPlacements, merged.window.touchedDebugger);

    merged.debuggerAsRead    = prefs.debuggerAsRead;
    merged.isDebuggerChanged = prefs.isDebuggerChanged;

    m_before = std::make_unique<GlobalUserPrefs> (merged);
    m_atStop = std::make_unique<GlobalUserPrefs> (prefs);

    return merged;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryPrefs::Find
//
////////////////////////////////////////////////////////////////////////////////

const JsonValue * TemporaryPrefs::Find (const JsonValue * object, const std::string & key)
{
    const JsonValue  * found = nullptr;



    if (object != nullptr && object->GetType() == JsonType::Object)
    {
        for (const auto & [name, value] : object->GetObjectEntries())
        {
            if (name == key)
            {
                found = &value;
            }
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryPrefs::IsSame
//
////////////////////////////////////////////////////////////////////////////////

bool TemporaryPrefs::IsSame (const JsonValue * a, const JsonValue * b)
{
    return (a == nullptr || b == nullptr) ? a == b : UserConfigStore::AreJsonEqual (*a, *b);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryPrefs::IsList
//
//  An array of strings or of files, where each element is added and removed
//  by itself.
//
////////////////////////////////////////////////////////////////////////////////

bool TemporaryPrefs::IsList (const JsonValue & value)
{
    bool  isList = value.GetType() == JsonType::Array;



    for (size_t i = 0; isList && i < value.GetArraySize(); i++)
    {
        const JsonValue  & element = value.GetArrayElement (i);



        isList = element.GetType() == JsonType::String || Find (&element, kpszPathKey) != nullptr;
    }

    return isList;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryPrefs::IsInList
//
////////////////////////////////////////////////////////////////////////////////

bool TemporaryPrefs::IsInList (const JsonValue & list, const JsonValue & element)
{
    bool  isFound = false;



    for (size_t i = 0; !isFound && i < list.GetArraySize(); i++)
    {
        isFound = UserConfigStore::AreJsonEqual (list.GetArrayElement (i), element);
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryPrefs::IsPlacementKey
//
////////////////////////////////////////////////////////////////////////////////

bool TemporaryPrefs::IsPlacementKey (const std::string & key)
{
    return key == "x" || key == "y" || key == kpszWidthKey || key == "h" || key == "max" || key == "maximized";
}





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryPrefs::MergeValue
//
//  The value to write for one key, or nullopt for a key that isn't written.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<JsonValue> TemporaryPrefs::MergeValue (const JsonValue * before, const JsonValue * atStop, const JsonValue * current)
{
    std::optional<JsonValue>  merged;
    bool                      isObject = false;
    bool                      isList   = false;



    if (IsSame (atStop, current))
    {
        if (before != nullptr)
        {
            merged = *before;
        }
    }
    else if (current != nullptr)
    {
        isObject = atStop != nullptr && atStop->GetType() == JsonType::Object && current->GetType() == JsonType::Object;
        isList   = atStop != nullptr && IsList (*atStop) && IsList (*current);

        merged = isObject ? MergeObject (before, *atStop, *current)
               : isList   ? MergeList   (before, *atStop, *current)
                          : *current;
    }

    return merged;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryPrefs::MergeObject
//
//  A window's position and size are one value: after the window moves, each
//  of them is the current one.
//
////////////////////////////////////////////////////////////////////////////////

JsonValue TemporaryPrefs::MergeObject (const JsonValue * before, const JsonValue & atStop, const JsonValue & current)
{
    std::vector<std::pair<std::string, JsonValue>>  merged;
    std::optional<JsonValue>                        value;
    bool                                            hasMoved = false;



    if (Find (&current, kpszWidthKey) != nullptr)
    {
        for (const auto & [key, field] : current.GetObjectEntries())
        {
            hasMoved = hasMoved || (IsPlacementKey (key) && !IsSame (Find (&atStop, key), &field));
        }
    }

    for (const auto & [key, field] : current.GetObjectEntries())
    {
        value = (hasMoved && IsPlacementKey (key)) ? field : MergeValue (Find (before, key), Find (&atStop, key), &field);

        if (value.has_value())
        {
            merged.emplace_back (key, *value);
        }
    }

    if (before != nullptr && before->GetType() == JsonType::Object)
    {
        for (const auto & [key, field] : before->GetObjectEntries())
        {
            if (Find (&atStop, key) == nullptr && Find (&current, key) == nullptr)
            {
                merged.emplace_back (key, field);
            }
        }
    }

    return JsonValue (std::move (merged));
}





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryPrefs::MergeList
//
//  The current list without the elements added between Start and Stop, and
//  with the ones removed then.
//
////////////////////////////////////////////////////////////////////////////////

JsonValue TemporaryPrefs::MergeList (const JsonValue * before, const JsonValue & atStop, const JsonValue & current)
{
    std::vector<JsonValue>  merged;
    JsonValue               earlier (std::vector<JsonValue> {});



    if (before != nullptr && IsList (*before))
    {
        earlier = *before;
    }

    for (size_t i = 0; i < current.GetArraySize(); i++)
    {
        const JsonValue  & element = current.GetArrayElement (i);



        if (!IsInList (atStop, element) || IsInList (earlier, element))
        {
            merged.push_back (element);
        }
    }

    for (size_t i = 0; i < earlier.GetArraySize(); i++)
    {
        const JsonValue  & element = earlier.GetArrayElement (i);



        if (!IsInList (atStop, element) && !IsInList (current, element))
        {
            merged.push_back (element);
        }
    }

    return JsonValue (std::move (merged));
}





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryPrefs::GetRecentDisks
//
////////////////////////////////////////////////////////////////////////////////

std::vector<TemporaryPrefs::RecentDisk> TemporaryPrefs::GetRecentDisks (const GlobalUserPrefs & prefs)
{
    std::vector<RecentDisk>  disks;



    for (size_t i = 0; i < prefs.recentDisks.size(); i++)
    {
        disks.emplace_back (prefs.recentDisks[i], i < prefs.recentDiskLoadedAt.size() ? prefs.recentDiskLoadedAt[i] : 0);
    }

    return disks;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryPrefs::FindRecentDisk
//
////////////////////////////////////////////////////////////////////////////////

const TemporaryPrefs::RecentDisk * TemporaryPrefs::FindRecentDisk (const std::vector<RecentDisk> & disks, const std::string & path)
{
    auto  found = std::find_if (disks.begin(), disks.end(), [&path] (const RecentDisk & disk) { return disk.first == path; });



    return found != disks.end() ? &*found : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryPrefs::MergeRecentDisks
//
//  A disk loaded only between Start and Stop isn't in the list, and one that
//  was in it at Start has its time from then. The list is most recent first.
//
////////////////////////////////////////////////////////////////////////////////

void TemporaryPrefs::MergeRecentDisks (const GlobalUserPrefs & prefs, GlobalUserPrefs & ioMerged) const
{
    std::vector<RecentDisk>  before  = GetRecentDisks (*m_before);
    std::vector<RecentDisk>  atStop  = GetRecentDisks (*m_atStop);
    std::vector<RecentDisk>  current = GetRecentDisks (prefs);
    std::vector<RecentDisk>  merged;



    for (const RecentDisk & disk : current)
    {
        const RecentDisk  * stopped = FindRecentDisk (atStop, disk.first);
        const RecentDisk  * started = FindRecentDisk (before, disk.first);



        if (stopped == nullptr || stopped->second != disk.second)
        {
            merged.push_back (disk);
        }
        else if (started != nullptr)
        {
            merged.push_back (*started);
        }
    }

    for (const RecentDisk & disk : before)
    {
        if (FindRecentDisk (atStop, disk.first) == nullptr && FindRecentDisk (current, disk.first) == nullptr)
        {
            merged.push_back (disk);
        }
    }

    std::stable_sort (merged.begin(), merged.end(), [] (const RecentDisk & a, const RecentDisk & b) { return a.second > b.second; });

    ioMerged.recentDisks.clear();
    ioMerged.recentDiskLoadedAt.clear();

    for (const auto & [path, loadedAt] : merged)
    {
        ioMerged.recentDisks.push_back        (path);
        ioMerged.recentDiskLoadedAt.push_back (loadedAt);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryPrefs::RemoveTouched
//
////////////////////////////////////////////////////////////////////////////////

void TemporaryPrefs::RemoveTouched (
    const std::map<std::string, GlobalUserPrefs::WindowBounds>  & current,
    const std::map<std::string, GlobalUserPrefs::WindowBounds>  & merged,
    std::vector<std::string>                                    & ioTouched)
{
    std::erase_if (ioTouched, [&current, &merged] (const std::string & key)
    {
        auto  now  = current.find (key);
        auto  kept = merged.find  (key);
        bool  isIn = now != current.end() && kept != merged.end();



        return !isIn || now->second.x != kept->second.x || now->second.y != kept->second.y || now->second.w != kept->second.w ||
               now->second.h != kept->second.h || now->second.maximized != kept->second.maximized;
    });
}





