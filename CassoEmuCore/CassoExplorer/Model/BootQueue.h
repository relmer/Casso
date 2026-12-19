#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BootQueue
//
//  The disk images waiting to be booted, in the order they are booted. An
//  image a connection wrote goes first. The rest go by their Level, worked
//  out again for each boot, so a tab switch or a new selection reorders
//  them and doesn't remove any. Within a level, the images in view in a list or
//  the preview go first, then the images of the folders being swept for
//  thumbnails, ordered by the rank of the folder each is in and then by
//  when each was added. Not thread-safe; ExplorerBootWorker locks it.
//
////////////////////////////////////////////////////////////////////////////////

class BootQueue
{
public:
    enum class Urgency { Connection, InView, Folder };

    //  An image's place by the tabs: selected in the active tab, selected
    //  in another tab, in the active tab, or none of those.
    enum class Level { SelectedActive, Selected, ActiveTab, Other };

    struct Item
    {
        std::wstring  path;
        std::string   model;
        std::string   source;
        Urgency       urgency = Urgency::InView;
    };

    //  A folder's rank: lower is booted sooner.
    using RankFn  = std::function<int (const std::wstring & folder)>;
    using LevelFn = std::function<Level (const std::wstring & path)>;

    //  False for a path already waiting. A folder image already waiting
    //  that is added again as in view moves up to the end of the in-view
    //  images, and true is returned.
    bool    TryAdd      (Item item);

    //  The next image to boot, removed. False when nothing is waiting.
    //  With no level function, every image is Level::Other.
    bool    TryTakeNext (const LevelFn & level, const RankFn & rank, Item & outItem);

    bool    Contains    (const std::wstring & path) const;

    //  Moves a waiting image ahead of the others of its level, as an in-view
    //  image. False for a path not waiting or a connection's.
    bool    MoveToFront (const std::wstring & path);
    size_t  GetCount    () const { return m_items.size(); }
    void    Clear       ()       { m_items.clear(); }

    //  Removes every folder image and returns the count removed.
    size_t  RemoveFolderImages ();

private:
    std::deque<Item>::iterator  Find          (const std::wstring & path);
    std::deque<Item>::iterator  FindFirstFrom (Urgency urgency);

    std::deque<Item>  m_items;
};
