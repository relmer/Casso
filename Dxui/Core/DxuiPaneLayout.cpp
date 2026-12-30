#include "Pch.h"

#include "DxuiPaneLayout.h"
#include "DxuiPaneLayoutArranger.h"
#include "DxuiPaneLayoutText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::MakeSingle
//
////////////////////////////////////////////////////////////////////////////////

DxuiPaneLayout DxuiPaneLayout::MakeSingle (const std::wstring & pane)
{
    DxuiPaneLayout  layout;



    layout.m_root = MakeTabs (pane);
    return layout;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::CopyFrom
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPaneLayout::CopyFrom (const DxuiPaneLayout & other)
{
    if (&other == this)
    {
        return;
    }

    m_root       = CloneNode (other.m_root.get());
    m_floating   = other.m_floating;
    m_autoHidden = other.m_autoHidden;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::CloneNode
//
////////////////////////////////////////////////////////////////////////////////

std::unique_ptr<DxuiPaneLayoutNode> DxuiPaneLayout::CloneNode (const Node * node)
{
    std::unique_ptr<Node>  copy;



    if (node == nullptr)
    {
        return copy;
    }

    copy             = std::make_unique<Node>();
    copy->kind       = node->kind;
    copy->horizontal = node->horizontal;
    copy->ratio      = node->ratio;
    copy->panes      = node->panes;
    copy->active     = node->active;
    copy->first      = CloneNode (node->first.get());
    copy->second     = CloneNode (node->second.get());

    return copy;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::MakeTabs
//
////////////////////////////////////////////////////////////////////////////////

std::unique_ptr<DxuiPaneLayoutNode> DxuiPaneLayout::MakeTabs (const std::wstring & pane)
{
    std::unique_ptr<Node>  node = std::make_unique<Node>();



    node->kind  = Node::Kind::Tabs;
    node->panes = { pane };
    return node;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::FindGroup
//
////////////////////////////////////////////////////////////////////////////////

DxuiPaneLayoutNode * DxuiPaneLayout::FindGroup (Node * node, const std::wstring & pane)
{
    Node *  found = nullptr;



    if (node == nullptr)
    {
        return nullptr;
    }

    if (node->kind == Node::Kind::Tabs)
    {
        return (std::find (node->panes.begin(), node->panes.end(), pane) != node->panes.end()) ? node : nullptr;
    }

    found = FindGroup (node->first.get(), pane);
    return (found != nullptr) ? found : FindGroup (node->second.get(), pane);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::FindParent
//
//  The split directly holding `child`, or null.
//
////////////////////////////////////////////////////////////////////////////////

DxuiPaneLayoutNode * DxuiPaneLayout::FindParent (Node * node, const Node * child)
{
    Node *  found = nullptr;



    if (node == nullptr || node->kind != Node::Kind::Split)
    {
        return nullptr;
    }

    if (node->first.get() == child || node->second.get() == child)
    {
        return node;
    }

    found = FindParent (node->first.get(), child);
    return (found != nullptr) ? found : FindParent (node->second.get(), child);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::FindSubtree
//
//  The largest node holding `pane` whose panes are all among `panes`: what
//  is left of the side of a split a pane was taken from.
//
////////////////////////////////////////////////////////////////////////////////

DxuiPaneLayoutNode * DxuiPaneLayout::FindSubtree (Node * node, const std::wstring & pane, const std::vector<std::wstring> & panes)
{
    std::vector<std::wstring>  held;
    bool                       allListed = true;



    if (node == nullptr || FindGroup (node, pane) == nullptr)
    {
        return nullptr;
    }

    CollectPanes (node, held);

    for (const std::wstring & each : held)
    {
        allListed = allListed && (std::find (panes.begin(), panes.end(), each) != panes.end());
    }

    if (allListed || node->kind != Node::Kind::Split)
    {
        return allListed ? node : nullptr;
    }

    return (FindGroup (node->first.get(), pane) != nullptr) ? FindSubtree (node->first.get(), pane, panes)
                                                           : FindSubtree (node->second.get(), pane, panes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::CollectPanes
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPaneLayout::CollectPanes (const Node * node, std::vector<std::wstring> & out)
{
    if (node == nullptr)
    {
        return;
    }

    if (node->kind == Node::Kind::Tabs)
    {
        out.insert (out.end(), node->panes.begin(), node->panes.end());
        return;
    }

    CollectPanes (node->first.get(),  out);
    CollectPanes (node->second.get(), out);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::IsDocked
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPaneLayout::IsDocked (const std::wstring & pane) const
{
    return FindGroup (m_root.get(), pane) != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::IsFloating
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPaneLayout::IsFloating (const std::wstring & pane) const
{
    return std::any_of (m_floating.begin(), m_floating.end(), [&] (const Floating & f) { return f.pane == pane; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::IsAutoHidden
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPaneLayout::IsAutoHidden (const std::wstring & pane) const
{
    return std::any_of (m_autoHidden.begin(), m_autoHidden.end(), [&] (const AutoHidden & h) { return h.pane == pane; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::Contains
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPaneLayout::Contains (const std::wstring & pane) const
{
    return IsDocked (pane) || IsFloating (pane) || IsAutoHidden (pane);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::GetGroup
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> DxuiPaneLayout::GetGroup (const std::wstring & pane) const
{
    const Node *  group = FindGroup (m_root.get(), pane);



    return (group != nullptr) ? group->panes : std::vector<std::wstring>();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::GetActive
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiPaneLayout::GetActive (const std::wstring & pane) const
{
    const Node *  group = FindGroup (m_root.get(), pane);



    return (group != nullptr && group->active >= 0 && group->active < (int) group->panes.size()) ? group->panes[(size_t) group->active] : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::GetFloatingWindow
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiPaneLayout::GetFloatingWindow (const std::wstring & pane) const
{
    for (const Floating & floating : m_floating)
    {
        if (floating.pane == pane)
        {
            return floating.window;
        }
    }

    return std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::GetFloatingPanes
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> DxuiPaneLayout::GetFloatingPanes (const std::wstring & window) const
{
    std::vector<std::wstring>  panes;



    for (const Floating & floating : m_floating)
    {
        if (floating.window == window)
        {
            panes.push_back (floating.pane);
        }
    }

    return panes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::GetFloatingActive
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiPaneLayout::GetFloatingActive (const std::wstring & window) const
{
    std::wstring  first;



    for (const Floating & floating : m_floating)
    {
        if (floating.window != window)
        {
            continue;
        }

        if (floating.isActive)
        {
            return floating.pane;
        }

        first = first.empty() ? floating.pane : first;
    }

    return first;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::RemoveFrom
//
//  Takes a pane out of the tree under `slot`. A group left empty goes, and a
//  split left with one side is replaced by that side.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPaneLayout::RemoveFrom (std::unique_ptr<Node> & slot, const std::wstring & pane)
{
    bool  removed = false;



    if (slot == nullptr)
    {
        return false;
    }

    if (slot->kind == Node::Kind::Tabs)
    {
        auto  found = std::find (slot->panes.begin(), slot->panes.end(), pane);

        if (found == slot->panes.end())
        {
            return false;
        }

        slot->panes.erase (found);
        slot->active = std::clamp (slot->active, 0, std::max (0, (int) slot->panes.size() - 1));

        if (slot->panes.empty())
        {
            slot.reset();
        }

        return true;
    }

    removed = RemoveFrom (slot->first, pane) || RemoveFrom (slot->second, pane);

    if (slot->first == nullptr)
    {
        slot = std::move (slot->second);
    }
    else if (slot->second == nullptr)
    {
        slot = std::move (slot->first);
    }

    return removed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::Detach
//
//  Out of wherever the pane is: the tree, the floating list, the edges.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPaneLayout::Detach (const std::wstring & pane)
{
    bool    removed = RemoveFrom (m_root, pane);
    size_t  before  = m_floating.size() + m_autoHidden.size();



    std::erase_if (m_floating,   [&] (const Floating & f)   { return f.pane == pane; });
    std::erase_if (m_autoHidden, [&] (const AutoHidden & h) { return h.pane == pane; });

    //  A window that lost the tab it showed shows another.
    FixActiveTabs();

    return removed || (m_floating.size() + m_autoHidden.size()) != before;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::Split
//
//  The group becomes a split of itself and the added node, the added node on
//  the given side.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPaneLayout::Split (Node & group, std::unique_ptr<Node> added, DxuiDockSide side)
{
    std::unique_ptr<Node>  existing = std::make_unique<Node> (std::move (group));
    bool                   isFirst  = (side == DxuiDockSide::Left || side == DxuiDockSide::Top);



    //  The group's contents moved out above; it starts again as a new node.
    group            = Node();
    group.kind       = Node::Kind::Split;
    group.horizontal = (side == DxuiDockSide::Left || side == DxuiDockSide::Right);
    group.ratio      = 0.5f;
    group.first      = isFirst ? std::move (added)    : std::move (existing);
    group.second     = isFirst ? std::move (existing) : std::move (added);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::GetHome
//
//  A docked pane's home from its place in the tree; a floating or auto-hidden
//  one's as it was saved when the pane left the tree.
//
////////////////////////////////////////////////////////////////////////////////

DxuiPaneLayout::Home DxuiPaneLayout::GetHome (const std::wstring & pane) const
{
    Home    home;
    Node *  group  = FindGroup (m_root.get(), pane);
    Node *  parent = nullptr;
    bool    first  = false;



    for (const Floating & floating : m_floating)
    {
        home = (floating.pane == pane) ? static_cast<const Home &> (floating) : home;
    }

    for (const AutoHidden & hidden : m_autoHidden)
    {
        home = (hidden.pane == pane) ? static_cast<const Home &> (hidden) : home;
    }

    if (group == nullptr)
    {
        return home;
    }

    home.homePane = GetNeighbor (pane);

    if (group->panes.size() > 1)
    {
        home.homeIndex = (int) (std::find (group->panes.begin(), group->panes.end(), pane) - group->panes.begin());
        return home;
    }

    parent = FindParent (m_root.get(), group);

    if (parent != nullptr)
    {
        first          = (parent->first.get() == group);
        home.homeRatio = parent->ratio;
        home.homeSide  = parent->horizontal ? (first ? DxuiDockSide::Left : DxuiDockSide::Right)
                                            : (first ? DxuiDockSide::Top  : DxuiDockSide::Bottom);

        CollectPanes (first ? parent->second.get() : parent->first.get(), home.homeSiblings);

        home.homeSplit = !home.homeSiblings.empty();
        home.homePane  = !home.homeSplit ? home.homePane
                       : (first ? home.homeSiblings.front() : home.homeSiblings.back());
    }

    return home;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::GetNeighbor
//
//  The pane a pane sits beside: another in its group, else the one next to
//  it in the tree. Where it goes back to when it docks again.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiPaneLayout::GetNeighbor (const std::wstring & pane) const
{
    std::vector<std::wstring>  order;
    std::function<void (const Node *)>  walk = [&] (const Node * node)
    {
        if (node == nullptr)
        {
            return;
        }

        if (node->kind == Node::Kind::Tabs)
        {
            order.insert (order.end(), node->panes.begin(), node->panes.end());
            return;
        }

        walk (node->first.get());
        walk (node->second.get());
    };
    const Node *  group = FindGroup (m_root.get(), pane);



    if (group != nullptr)
    {
        for (const std::wstring & other : group->panes)
        {
            if (other != pane)
            {
                return other;
            }
        }
    }

    walk (m_root.get());

    for (size_t i = 0; i < order.size(); i++)
    {
        if (order[i] == pane)
        {
            return (i + 1 < order.size()) ? order[i + 1] : ((i > 0) ? order[i - 1] : std::wstring());
        }
    }

    return std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::GetNeighborOutside
//
//  The pane next to a group in the tree, after it or else before it, that is
//  not one of the group: where every pane of a group floated together goes
//  back to, since its own neighbors float with it.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiPaneLayout::GetNeighborOutside (const std::vector<std::wstring> & panes) const
{
    std::vector<std::wstring>  order;
    std::function<void (const Node *)>  walk = [&] (const Node * node)
    {
        if (node == nullptr)
        {
            return;
        }

        if (node->kind == Node::Kind::Tabs)
        {
            order.insert (order.end(), node->panes.begin(), node->panes.end());
            return;
        }

        walk (node->first.get());
        walk (node->second.get());
    };
    auto  isMember = [&panes] (const std::wstring & pane) { return std::ranges::find (panes, pane) != panes.end(); };
    auto  at       = order.end();



    walk (m_root.get());

    at = std::ranges::find_if (order, isMember);

    if (at == order.end())
    {
        return std::wstring();
    }

    for (auto after = at; after != order.end(); ++after)
    {
        if (!isMember (*after))
        {
            return *after;
        }
    }

    for (auto before = at; before != order.begin(); )
    {
        --before;

        if (!isMember (*before))
        {
            return *before;
        }
    }

    return std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::MakeWindowKey
//
//  A key no floating window has: the name given, or with a number after it.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiPaneLayout::MakeWindowKey (const std::wstring & preferred) const
{
    std::wstring  key    = preferred;
    int           number = 2;
    auto          isUsed = [this] (const std::wstring & candidate)
    {
        return std::ranges::any_of (m_floating, [&candidate] (const Floating & f) { return f.window == candidate; });
    };



    while (isUsed (key))
    {
        key = std::format (L"{}#{}", preferred, number++);
    }

    return key;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::FixActiveTabs
//
//  Every floating window shows exactly one tab: its first when none is
//  marked, the first marked when several are. An entry with no window is a
//  window of its own.
//
//  A WINDOW KEYED BY A PANE'S NAME HOLDS THAT PANE. A window whose key pane
//  left it, docked, closed or torn out, takes its first pane's name where no
//  other window has it, and otherwise a key no pane has; so a pane's name,
//  where it is a key at all, is always its own window's.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPaneLayout::FixActiveTabs()
{
    std::vector<std::wstring>  seen;
    std::vector<std::wstring>  keys;



    for (Floating & floating : m_floating)
    {
        floating.window = floating.window.empty() ? floating.pane : floating.window;

        if (std::ranges::find (keys, floating.window) == keys.end())
        {
            keys.push_back (floating.window);
        }
    }

    //  Until nothing changes: a window can take its pane's name only once the
    //  window that had it has given it up, which a later key may do.
    for (size_t pass = 0, changed = 1; changed > 0 && pass <= keys.size(); pass++)
    {
        changed = 0;

        for (std::wstring & key : keys)
        {
            std::vector<std::wstring>  panes   = GetFloatingPanes (key);
            bool                       isOwn   = panes.empty() || std::ranges::find (panes, key) != panes.end();
            bool                       isTaken = false;
            std::wstring               rekey;



            if (isOwn)
            {
                continue;
            }

            isTaken = std::ranges::any_of (m_floating, [&] (const Floating & f) { return f.window == panes.front(); });
            rekey   = !isTaken ? panes.front() : (Contains (key) ? MakeWindowKey (panes.front()) : key);

            if (rekey == key)
            {
                continue;
            }

            for (Floating & floating : m_floating)
            {
                floating.window = (floating.window == key) ? rekey : floating.window;
            }

            key = rekey;
            changed++;
        }
    }

    for (Floating & floating : m_floating)
    {
        bool  isFirst = std::ranges::find (seen, floating.window) == seen.end();
        bool  hasOne  = false;



        if (!isFirst)
        {
            continue;
        }

        seen.push_back (floating.window);

        for (Floating & other : m_floating)
        {
            if (other.window != floating.window)
            {
                continue;
            }

            other.isActive = other.isActive && !hasOne;
            hasOne         = hasOne || other.isActive;
        }

        floating.isActive = floating.isActive || !hasOne;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::DockToSide
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPaneLayout::DockToSide (const std::wstring & pane, const std::wstring & target, DxuiDockSide side)
{
    Node *  group = nullptr;



    if (pane == target || !Contains (pane) || !IsDocked (target))
    {
        return false;
    }

    Detach (pane);
    group = FindGroup (m_root.get(), target);
    Split (*group, MakeTabs (pane), side);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::DockBesideWell
//
//  Beside the whole document well rather than one group in it: a split of
//  the smallest subtree holding every document group. With no document group
//  left once the pane is taken out, it docks beside the target's group.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPaneLayout::DockBesideWell (const std::wstring & pane, const std::wstring & target, DxuiDockSide side,
                                     const GroupFn & isDocument)
{
    Node *  well  = nullptr;
    int     count = 0;



    if (pane == target || !Contains (pane) || !IsDocked (target))
    {
        return false;
    }

    Detach (pane);
    count = CountDocumentGroups (m_root.get(), isDocument);
    well  = (count > 0) ? FindWell (m_root.get(), isDocument, count) : nullptr;
    well  = (well != nullptr) ? well : FindGroup (m_root.get(), target);
    Split (*well, MakeTabs (pane), side);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::CountDocumentGroups
//
////////////////////////////////////////////////////////////////////////////////

int DxuiPaneLayout::CountDocumentGroups (const Node * node, const GroupFn & isDocument)
{
    if (node == nullptr)
    {
        return 0;
    }

    if (node->kind == Node::Kind::Tabs)
    {
        return (isDocument && isDocument (node->panes)) ? 1 : 0;
    }

    return CountDocumentGroups (node->first.get(), isDocument) + CountDocumentGroups (node->second.get(), isDocument);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::FindWell
//
//  The deepest node under `node` holding all `count` document groups.
//
////////////////////////////////////////////////////////////////////////////////

DxuiPaneLayoutNode * DxuiPaneLayout::FindWell (Node * node, const GroupFn & isDocument, int count)
{
    Node *  found = nullptr;



    if (node == nullptr || CountDocumentGroups (node, isDocument) < count)
    {
        return nullptr;
    }

    if (node->kind == Node::Kind::Split)
    {
        found = FindWell (node->first.get(), isDocument, count);
        found = (found != nullptr) ? found : FindWell (node->second.get(), isDocument, count);
    }

    return (found != nullptr) ? found : node;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::DockToEdge
//
//  Against the window's own edge: a split of the whole tree. A pane already
//  alone against that edge stays where it is.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPaneLayout::DockToEdge (const std::wstring & pane, DxuiDockSide side)
{
    bool          isFirst    = (side == DxuiDockSide::Left || side == DxuiDockSide::Top);
    bool          horizontal = (side == DxuiDockSide::Left || side == DxuiDockSide::Right);
    const Node *  edge       = nullptr;



    if (!Contains (pane))
    {
        return false;
    }

    if (m_root != nullptr && m_root->kind == Node::Kind::Split && m_root->horizontal == horizontal)
    {
        edge = isFirst ? m_root->first.get() : m_root->second.get();

        if (edge->kind == Node::Kind::Tabs && edge->panes.size() == 1 && edge->panes[0] == pane)
        {
            return false;
        }
    }

    if (m_root != nullptr && m_root->kind == Node::Kind::Tabs && m_root->panes.size() == 1 && m_root->panes[0] == pane)
    {
        return false;
    }

    Detach (pane);

    if (m_root == nullptr)
    {
        m_root = MakeTabs (pane);
        return true;
    }

    Split (*m_root, MakeTabs (pane), side);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::TabWith
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPaneLayout::TabWith (const std::wstring & pane, const std::wstring & target)
{
    Node *  group = nullptr;



    if (pane == target || !Contains (pane) || !IsDocked (target) || FindGroup (m_root.get(), target) == FindGroup (m_root.get(), pane))
    {
        return false;
    }

    Detach (pane);
    group = FindGroup (m_root.get(), target);
    group->panes.push_back (pane);
    group->active = (int) group->panes.size() - 1;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::TabWithAt
//
//  Into the target's group ahead of the tab at `index` (the group's count for
//  the end), as the active tab. Within its own group the pane moves there.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPaneLayout::TabWithAt (const std::wstring & pane, const std::wstring & target, int index)
{
    Node *  group = nullptr;
    Node *  from  = nullptr;
    int     at    = 0;
    int     was   = 0;



    if (pane == target || !Contains (pane) || !IsDocked (target))
    {
        return false;
    }

    group = FindGroup (m_root.get(), target);
    from  = FindGroup (m_root.get(), pane);
    at    = std::clamp (index, 0, (int) group->panes.size());

    if (from == group)
    {
        was = (int) (std::find (group->panes.begin(), group->panes.end(), pane) - group->panes.begin());
        at  = (at > was) ? at - 1 : at;

        if (at == was)
        {
            return false;
        }

        group->panes.erase  (group->panes.begin() + was);
        group->panes.insert (group->panes.begin() + at, pane);
        group->active = at;
        return true;
    }

    Detach (pane);
    group = FindGroup (m_root.get(), target);
    at    = std::clamp (index, 0, (int) group->panes.size());
    group->panes.insert (group->panes.begin() + at, pane);
    group->active = at;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::Float
//
//  Into a window of its own. A floating pane moved elsewhere keeps the home
//  it had when it first left the tree; one that shared a window leaves the
//  others there and takes a window of its own.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPaneLayout::Float (const std::wstring & pane, const std::wstring & monitorKey, const RECT & rectDip)
{
    Floating      entry;
    std::wstring  window = GetFloatingWindow (pane);
    bool          shared = false;



    if (!Contains (pane))
    {
        return false;
    }

    if (!window.empty())
    {
        shared = GetFloatingPanes (window).size() > 1;

        for (Floating & existing : m_floating)
        {
            if (existing.pane != pane)
            {
                continue;
            }

            existing.monitorKey = monitorKey;
            existing.rectDip    = rectDip;
            existing.window     = shared ? MakeWindowKey (pane) : existing.window;
            existing.isActive   = true;
        }

        FixActiveTabs();
        return true;
    }

    static_cast<Home &> (entry) = GetHome (pane);
    entry.pane                  = pane;
    entry.monitorKey            = monitorKey;
    entry.rectDip               = rectDip;
    entry.window                = MakeWindowKey (pane);
    entry.isActive              = true;

    Detach (pane);
    m_floating.push_back (entry);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::FloatGroup
//
//  Every pane of a group into one window, keyed by its first pane, in the
//  order given. Each docks back beside the pane next to the group, since the
//  ones beside it in the group float with it. A pane alone in its group has
//  a split to return to instead, as Float saves it.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPaneLayout::FloatGroup (const std::vector<std::wstring> & panes, const std::wstring & active,
                                 const std::wstring & monitorKey, const RECT & rectDip)
{
    std::wstring  home;
    std::wstring  window;



    if (panes.empty() || !std::ranges::all_of (panes, [this] (const std::wstring & pane) { return IsDocked (pane); }))
    {
        return false;
    }

    if (panes.size() == 1)
    {
        return Float (panes.front(), monitorKey, rectDip);
    }

    home   = GetNeighborOutside (panes);
    window = MakeWindowKey (panes.front());

    //  Out of the tree first, all of them: each Detach settles which tab
    //  every window shows, which would settle this one before its shown tab
    //  was in it.
    for (const std::wstring & pane : panes)
    {
        Detach (pane);
    }

    for (const std::wstring & pane : panes)
    {
        Floating  entry;



        entry.pane       = pane;
        entry.monitorKey = monitorKey;
        entry.rectDip    = rectDip;
        entry.homePane   = home;
        entry.window     = window;
        entry.isActive   = pane == active;

        m_floating.push_back (entry);
    }

    FixActiveTabs();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::FloatInto
//
//  Each pane floats first, so a docked pane takes its home as Float gives
//  it, and then joins the window with the window's monitor and rect.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPaneLayout::FloatInto (const std::vector<std::wstring> & panes, const std::wstring & window, size_t index, const std::wstring & active)
{
    std::vector<std::wstring>  tabs   = GetFloatingPanes (window);
    Floating                   target;
    bool                       isFree = false;



    isFree = !panes.empty() && !tabs.empty() && std::ranges::find (panes, active) != panes.end() &&
             std::ranges::none_of (panes, [&tabs] (const std::wstring & pane) { return std::ranges::find (tabs, pane) != tabs.end(); });

    if (!isFree)
    {
        return false;
    }

    target = *std::ranges::find_if (m_floating, [&window] (const Floating & f) { return f.window == window; });

    for (const std::wstring & pane : panes)
    {
        if (!IsFloating (pane) && !Float (pane, target.monitorKey, target.rectDip))
        {
            return false;
        }

        for (Floating & entry : m_floating)
        {
            if (entry.pane == pane)
            {
                entry.window     = window;
                entry.monitorKey = target.monitorKey;
                entry.rectDip    = target.rectDip;
            }
        }
    }

    index = std::min (index, tabs.size());
    tabs.insert (tabs.begin() + (ptrdiff_t) index, panes.begin(), panes.end());

    SetFloatingTabs (window, tabs, active);
    FixActiveTabs();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::SetFloatingRect
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPaneLayout::SetFloatingRect (const std::wstring & window, const std::wstring & monitorKey, const RECT & rectDip)
{
    bool  changed = false;



    for (Floating & floating : m_floating)
    {
        if (floating.window != window)
        {
            continue;
        }

        changed             = changed || floating.monitorKey != monitorKey || EqualRect (&floating.rectDip, &rectDip) == FALSE;
        floating.monitorKey = monitorKey;
        floating.rectDip    = rectDip;
    }

    return changed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::SetFloatingTabs
//
//  The window's entries take the order given, in the place its first entry
//  had among the others. Refused unless `panes` are exactly the window's.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPaneLayout::SetFloatingTabs (const std::wstring & window, const std::vector<std::wstring> & panes, const std::wstring & active)
{
    std::vector<std::wstring>  had      = GetFloatingPanes (window);
    std::vector<Floating>      reordered;
    std::vector<Floating>      entries;
    bool                       isPlaced = false;
    bool                       changed  = false;



    if (had.size() != panes.size() || !std::ranges::is_permutation (had, panes) || std::ranges::find (panes, active) == panes.end())
    {
        return false;
    }

    for (const std::wstring & pane : panes)
    {
        Floating  entry = *std::ranges::find_if (m_floating, [&pane] (const Floating & f) { return f.pane == pane; });



        changed        = changed || entry.isActive != (pane == active);
        entry.isActive = pane == active;
        entries.push_back (entry);
    }

    changed = changed || had != panes;

    for (const Floating & floating : m_floating)
    {
        if (floating.window != window)
        {
            reordered.push_back (floating);
        }
        else if (!isPlaced)
        {
            reordered.insert (reordered.end(), entries.begin(), entries.end());
            isPlaced = true;
        }
    }

    m_floating = std::move (reordered);
    return changed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::AutoHide
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPaneLayout::AutoHide (const std::wstring & pane, DxuiDockSide edge)
{
    AutoHidden  entry;



    if (!Contains (pane) || IsAutoHidden (pane))
    {
        return false;
    }

    static_cast<Home &> (entry) = GetHome (pane);
    entry.pane                  = pane;
    entry.edge                  = edge;

    Detach (pane);
    m_autoHidden.push_back (entry);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::DockBack
//
//  A floating or auto-hidden pane that was alone on its side of a split is
//  split off there again at the split's ratio. One that shared its group is
//  inserted at its index among the group's tabs, or at the end when the group
//  now has fewer tabs, and is the group's active tab. When the pane it was
//  beside is not docked any more, it goes against the right edge.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPaneLayout::DockBack (const std::wstring & pane)
{
    Home    home    = GetHome (pane);
    Node *  group   = nullptr;
    Node *  subtree = nullptr;
    int     at      = 0;



    if (!IsFloating (pane) && !IsAutoHidden (pane))
    {
        return false;
    }

    Detach (pane);
    group   = home.homePane.empty() ? nullptr : FindGroup (m_root.get(), home.homePane);
    subtree = (group != nullptr && home.homeSplit) ? FindSubtree (m_root.get(), home.homePane, home.homeSiblings) : nullptr;

    if (subtree != nullptr)
    {
        Split (*subtree, MakeTabs (pane), home.homeSide);
        subtree->ratio = home.homeRatio;
    }
    else if (group != nullptr)
    {
        at = (home.homeIndex >= 0) ? std::min (home.homeIndex, (int) group->panes.size()) : (int) group->panes.size();

        group->panes.insert (group->panes.begin() + at, pane);
        group->active = at;
    }
    else if (m_root == nullptr)
    {
        m_root = MakeTabs (pane);
    }
    else
    {
        Split (*m_root, MakeTabs (pane), DxuiDockSide::Right);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::Activate
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPaneLayout::Activate (const std::wstring & pane)
{
    Node *  group = FindGroup (m_root.get(), pane);
    int     index = 0;



    if (group == nullptr)
    {
        return false;
    }

    index = (int) (std::find (group->panes.begin(), group->panes.end(), pane) - group->panes.begin());

    if (index == group->active)
    {
        return false;
    }

    group->active = index;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::Close
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPaneLayout::Close (const std::wstring & pane)
{
    return Detach (pane);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::Add
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPaneLayout::Add (const std::wstring & pane, const std::wstring & target)
{
    Node *  group = nullptr;



    if (pane.empty() || Contains (pane))
    {
        return false;
    }

    group = FindGroup (m_root.get(), target);

    if (group != nullptr)
    {
        group->panes.push_back (pane);
        group->active = (int) group->panes.size() - 1;
    }
    else if (m_root == nullptr)
    {
        m_root = MakeTabs (pane);
    }
    else
    {
        Split (*m_root, MakeTabs (pane), DxuiDockSide::Right);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::AddBefore
//
//  The new pane is inserted ahead of `sibling` in its group and becomes the
//  group's active tab. With no such sibling the pane is not added.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPaneLayout::AddBefore (const std::wstring & pane, const std::wstring & sibling)
{
    Node *  group = nullptr;
    int     index = 0;



    if (pane.empty() || Contains (pane))
    {
        return false;
    }

    group = FindGroup (m_root.get(), sibling);

    if (group == nullptr)
    {
        return false;
    }

    index = (int) (std::find (group->panes.begin(), group->panes.end(), sibling) - group->panes.begin());

    group->panes.insert (group->panes.begin() + index, pane);
    group->active = index;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::MoveByArrow
//
//  The nearest group whose area lies wholly in that direction from the pane's
//  own, measured between centers; the pane is tabbed into it. With none, the
//  pane goes against the window's edge on that side.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPaneLayout::MoveByArrow (const std::wstring & pane, DxuiDockSide direction, const RECT & areaDip,
                                  const ShownFn & shown, const MinSizeFn & minSize)
{
    std::vector<GroupRect>  groups  = Arrange (areaDip, shown, minSize);
    const GroupRect       * mine    = nullptr;
    const GroupRect       * nearest = nullptr;
    long                    best    = LONG_MAX;



    if (!IsDocked (pane))
    {
        return false;
    }

    for (const GroupRect & group : groups)
    {
        mine = (std::find (group.panes.begin(), group.panes.end(), pane) != group.panes.end()) ? &group : mine;
    }

    for (const GroupRect & group : groups)
    {
        long  dx      = 0;
        long  dy      = 0;
        bool  inPlace = false;

        if (mine == nullptr || &group == mine)
        {
            continue;
        }

        inPlace = (direction == DxuiDockSide::Left   && group.rect.right  <= mine->rect.left)   ||
                  (direction == DxuiDockSide::Right  && group.rect.left   >= mine->rect.right)  ||
                  (direction == DxuiDockSide::Top    && group.rect.bottom <= mine->rect.top)    ||
                  (direction == DxuiDockSide::Bottom && group.rect.top    >= mine->rect.bottom);

        if (!inPlace)
        {
            continue;
        }

        dx = ((group.rect.left + group.rect.right) - (mine->rect.left + mine->rect.right)) / 2;
        dy = ((group.rect.top + group.rect.bottom) - (mine->rect.top + mine->rect.bottom)) / 2;

        if (dx * dx + dy * dy < best)
        {
            best    = dx * dx + dy * dy;
            nearest = &group;
        }
    }

    if (nearest != nullptr)
    {
        return TabWith (pane, nearest->active);
    }

    return DockToEdge (pane, direction);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::Arrange
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiPaneLayout::GroupRect> DxuiPaneLayout::Arrange (const RECT & areaDip, const ShownFn & shown,
                                                                const MinSizeFn & minSize) const
{
    return DxuiPaneLayoutArranger (shown, minSize).Arrange (m_root.get(), areaDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::ArrangeSplits
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiPaneLayout::SplitRect> DxuiPaneLayout::ArrangeSplits (const RECT & areaDip, const ShownFn & shown,
                                                                      const MinSizeFn & minSize) const
{
    return DxuiPaneLayoutArranger (shown, minSize).ArrangeSplits (m_root.get(), areaDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::SetRatio
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPaneLayout::SetRatio (const std::wstring & path, float ratio)
{
    Node  * node = m_root.get();



    for (wchar_t step : path)
    {
        if (node == nullptr || node->kind != Node::Kind::Split)
        {
            return false;
        }

        node = (step == L'0') ? node->first.get() : node->second.get();
    }

    if (node == nullptr || node->kind != Node::Kind::Split)
    {
        return false;
    }

    node->ratio = std::clamp (ratio, 0.05f, 0.95f);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::DropUnknown
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPaneLayout::DropUnknown (const std::function<bool (const std::wstring & pane)> & isKnown)
{
    DropUnknownIn (m_root, isKnown);

    std::erase_if (m_floating,   [&] (const Floating & f)   { return !isKnown (f.pane); });
    std::erase_if (m_autoHidden, [&] (const AutoHidden & h) { return !isKnown (h.pane); });

    FixActiveTabs();

    for (Floating & floating : m_floating)
    {
        floating.homePane = isKnown (floating.homePane) ? floating.homePane : std::wstring();
    }

    for (AutoHidden & hidden : m_autoHidden)
    {
        hidden.homePane = isKnown (hidden.homePane) ? hidden.homePane : std::wstring();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::DropUnknownIn
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPaneLayout::DropUnknownIn (std::unique_ptr<Node> & slot, const std::function<bool (const std::wstring & pane)> & isKnown)
{
    std::vector<std::wstring>  unknown;



    if (slot == nullptr)
    {
        return;
    }

    if (slot->kind == Node::Kind::Tabs)
    {
        for (const std::wstring & pane : slot->panes)
        {
            if (!isKnown (pane))
            {
                unknown.push_back (pane);
            }
        }

        for (const std::wstring & pane : unknown)
        {
            RemoveFrom (slot, pane);
        }

        return;
    }

    DropUnknownIn (slot->first,  isKnown);
    DropUnknownIn (slot->second, isKnown);

    if (slot->first == nullptr)
    {
        slot = std::move (slot->second);
    }
    else if (slot->second == nullptr)
    {
        slot = std::move (slot->first);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::PlaceOnMonitors
//
//  A floating pane whose monitor is gone opens at the primary's work area's
//  top-left corner at the size it was saved at (FR-044).
//
////////////////////////////////////////////////////////////////////////////////

void DxuiPaneLayout::PlaceOnMonitors (const std::vector<Monitor> & monitors)
{
    const Monitor  * primary = nullptr;



    if (monitors.empty())
    {
        return;
    }

    primary = &monitors.front();

    for (const Monitor & monitor : monitors)
    {
        primary = monitor.isPrimary ? &monitor : primary;
    }

    for (Floating & floating : m_floating)
    {
        bool  present = std::any_of (monitors.begin(), monitors.end(),
                                     [&] (const Monitor & m) { return m.key == floating.monitorKey; });
        long  width   = floating.rectDip.right - floating.rectDip.left;
        long  height  = floating.rectDip.bottom - floating.rectDip.top;

        if (present)
        {
            continue;
        }

        floating.monitorKey = primary->key;
        floating.rectDip    = { primary->workDip.left, primary->workDip.top,
                                primary->workDip.left + width, primary->workDip.top + height };
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::ToText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiPaneLayout::ToText() const
{
    return DxuiPaneLayoutText::Write (*this);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiPaneLayout::TryParse
//
//  All or nothing: `out` is replaced only when DxuiPaneLayoutText reads the
//  whole text. The floating windows' active tabs are then repaired.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiPaneLayout::TryParse (const std::wstring & text, DxuiPaneLayout & out)
{
    DxuiPaneLayoutText::Parts  parts;
    DxuiPaneLayout             layout;



    if (!DxuiPaneLayoutText::TryRead (text, parts))
    {
        return false;
    }

    layout.m_root       = std::move (parts.root);
    layout.m_floating   = std::move (parts.floating);
    layout.m_autoHidden = std::move (parts.autoHidden);
    layout.FixActiveTabs();

    out = std::move (layout);
    return true;
}
