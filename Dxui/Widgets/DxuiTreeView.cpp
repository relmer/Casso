#include "Pch.h"
#include "Core/DxuiSystemSettings.h"
#include "Theme/DxuiTheme.h"
#include "Theme/DxuiRowLook.h"

#include "DxuiTreeView.h"
#include "DxuiListView.h"
#include "DxuiWarningBadge.h"
#include "DxuiStatusDot.h"

#include "Theme/DxuiColor.h"
#include "Core/DxuiUnicodeSymbols.h"
#include "Core/DxuiTextElide.h"
#include "Widgets/ListView/DxuiListIcons.h"
#include "Render/IDxuiPainter.h"
#include "Render/IDxuiTextRenderer.h"
#include "Core/DxuiEvents.h"
#include "Core/DxuiIconImage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RebuildFlatRows
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTreeView::RebuildFlatRows()
{
    std::vector<int>  path;
    size_t            i = 0;



    m_flatRows.clear();
    m_rowById.clear();

    for (i = 0; i < m_nodes.size(); ++i)
    {
        path.clear();
        path.push_back ((int) i);
        FlattenRecursive (m_nodes[i], path, 0);
    }

    //  Rows can go as well as come, so what was scrolled to may be gone.
    SetTopRow (m_topRow);

    if (m_highlight >= (int) m_flatRows.size())
    {
        m_highlight = m_flatRows.empty() ? -1 : (int) m_flatRows.size() - 1;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlattenRecursive
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTreeView::FlattenRecursive (const DxuiTreeNode & node, std::vector<int> & path, int depth)
{
    FlatRow  row;
    size_t   i = 0;



    if (node.dividerAbove)
    {
        FlatRow  divider;

        divider.depth   = depth;
        divider.divider = true;
        m_flatRows.push_back (divider);
    }

    row.pathStack = path;
    row.depth     = depth;
    m_rowById.try_emplace (node.id, (int) m_flatRows.size());
    m_flatRows.push_back (row);

    if (!node.expanded)
    {
        return;
    }

    for (i = 0; i < node.children.size(); ++i)
    {
        path.push_back ((int) i);
        FlattenRecursive (node.children[i], path, depth + 1);
        path.pop_back();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetPath
//
////////////////////////////////////////////////////////////////////////////////

std::vector<int> DxuiTreeView::GetPath (int flatIndex) const
{
    std::vector<int>  out;



    // An out-of-range index yields an empty path, which NodeAtMutable reads as
    // "no such node".
    if (flatIndex >= 0 && flatIndex < (int) m_flatRows.size())
    {
        out = m_flatRows[(size_t) flatIndex].pathStack;
    }

    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetNodeAt
//
////////////////////////////////////////////////////////////////////////////////

const DxuiTreeNode * DxuiTreeView::GetNodeAt (int flatIndex) const
{
    return const_cast<DxuiTreeView *> (this)->GetNodeAtMutable (flatIndex);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetNodeAtMutable
//
//  Resolves a flat row index to the node it names, for modification.
//
//  The tree is stored as nested vectors while the view addresses rows by a
//  single flat index, so every lookup has to walk a child PATH down from the
//  roots. The row's path is read in place, with no copy.
//
//  It cannot be written in terms of the const NodeAt without casting away
//  constness, and duplicating the descent is the lesser evil -- the walk is
//  short and the cast would be a lie about the object's constness.
//
//  Every index is bounds-checked at each level, so a stale flat index left
//  over from a collapsed or reloaded tree yields null rather than reading past
//  a child vector.
//
////////////////////////////////////////////////////////////////////////////////

DxuiTreeNode * DxuiTreeView::GetNodeAtMutable (int flatIndex)
{
    static const std::vector<int>    s_kNoPath;
    const std::vector<int>         & path   = (flatIndex >= 0 && flatIndex < (int) m_flatRows.size()) ? m_flatRows[(size_t) flatIndex].pathStack : s_kNoPath;
    DxuiTreeNode                   * cursor = nullptr;
    size_t                           i      = 0;
    int                              idx    = 0;



    if (!path.empty())
    {
        idx    = path[0];
        cursor = (idx >= 0 && idx < (int) m_nodes.size()) ? &m_nodes[(size_t) idx] : nullptr;

        for (i = 1; i < path.size() && cursor != nullptr; ++i)
        {
            idx    = path[i];
            cursor = (idx >= 0 && idx < (int) cursor->children.size())
                        ? &cursor->children[(size_t) idx]
                        : nullptr;
        }
    }

    return cursor;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsInteractive
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTreeView::IsInteractive (int flatIndex) const
{
    const DxuiTreeNode * n = GetNodeAt (flatIndex);



    return n != nullptr
        && m_enabled
        && n->capabilityFlag == DxuiTreeCapabilityFlag::Optional;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HitTestRow
//
//  Which visible row a point falls on, or -1.
//
//  A single divide suffices here -- unlike the menu bar's varying entry
//  heights -- because every tree row is the same height.
//
//  A point BELOW the last populated row is a miss, not the last row. Without
//  that clamp, clicking the empty space under a short tree would select its
//  final item, which reads as the control selecting something the user did not
//  click on.
//
//  A disabled tree reports a miss for every point, so the enabled test lives
//  here rather than at each call site.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiTreeView::HitTestRow (int x, int y) const
{
    int   relY    = 0;
    int   row     = -1;
    bool  inRange = false;



    inRange = m_enabled
              && x >= m_boundsDip.left && x < m_boundsDip.right
              && y >= m_boundsDip.top  && y < m_boundsDip.bottom
              && m_rowHeightPx > 0;

    //  A scrollbar's strip belongs to the bar, not to the row under it.
    inRange = inRange && x < m_boundsDip.left + GetContentWidthPx()
                      && y < m_boundsDip.top  + GetContentHeightPx();

    if (inRange)
    {
        relY = y - m_boundsDip.top;
        row  = m_topRow + relY / m_rowHeightPx;

        // Past the last populated row is a miss, not the last row, and a
        // divider is no row to click on.
        if (row >= (int) m_flatRows.size() || m_flatRows[(size_t) row].divider)
        {
            row = -1;
        }
    }

    return row;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HitTestTwisty
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTreeView::HitTestTwisty (int x, int y, int flatRow) const
{
    int    rowTop   = 0;
    int    rowDepth = 0;
    int    twistyX  = 0;
    bool   isHit    = false;



    UNREFERENCED_PARAMETER (y);

    if (flatRow >= 0 && flatRow < (int) m_flatRows.size())
    {
        rowDepth = m_flatRows[(size_t) flatRow].depth;
        rowTop   = m_boundsDip.top + flatRow * m_rowHeightPx;
        twistyX  = m_boundsDip.left + GetLeftPadPx() + rowDepth * m_indentPx - m_leftPx;
        isHit    = x >= twistyX && x < twistyX + m_twistyPx;

        UNREFERENCED_PARAMETER (rowTop);
    }

    return isHit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HitTestToggle
//
//  The checkbox and its label toggle the row, as a standalone checkbox and
//  its label do. The label's extent comes from the row's last paint; before
//  any paint only the checkbox counts. Past the end of the label a click
//  selects the row and toggles nothing, and so does a click on a row whose
//  checkbox can't change, such as a required drive's.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTreeView::HitTestToggle (int x, int y, int flatRow) const
{
    int   rowDepth  = 0;
    int   checkboxX = 0;
    int   right     = 0;
    bool  isHit     = false;



    UNREFERENCED_PARAMETER (y);

    if (m_showCheckboxes && flatRow >= 0 && flatRow < (int) m_flatRows.size())
    {
        rowDepth  = m_flatRows[(size_t) flatRow].depth;
        checkboxX = m_boundsDip.left + GetLeftPadPx() + rowDepth * m_indentPx + m_twistyPx - m_leftPx;
        right     = checkboxX + m_checkboxPx;

        //  The label is part of the toggle's target, scrolled as it is drawn.
        if (flatRow < (int) m_labelSpans.size() && m_labelSpans[(size_t) flatRow].y != 0)
        {
            right = (std::max) (right, (std::min) ((int) m_boundsDip.left + (int) m_labelSpans[(size_t) flatRow].y - m_leftPx, (int) m_boundsDip.right));
        }

        isHit = x >= checkboxX && x < right && IsInteractive (flatRow);
    }

    return isHit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetMouseHover
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTreeView::SetMouseHover (int x, int y)
{
    //  A row cut off by a scrollbar is not hovered through the bar; its
    //  highlight would show as a sliver along the bar's edge.
    m_hoverRow = IsOverScrollbar (POINT { x, y }) ? -1 : HitTestRow (x, y);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnLButtonDown
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTreeView::OnLButtonDown (int x, int y)
{
    int   row   = HitTestRow (x, y);
    bool  isHit = (row >= 0);



    //  A press on the chevron or the check box opens or checks the row on
    //  release and does not select it, so the highlight does not move to it.
    if (isHit)
    {
        m_pressedRow  = row;
        m_preClickRow = m_highlight;
        m_highlight   = (HitTestTwisty (x, y, row) || HitTestToggle (x, y, row)) ? m_highlight : row;
    }

    return isHit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnLButtonUp
//
//  Acts on the release: expand / collapse the twisty, toggle the checkbox, or
//  select the row.
//
//  A release only counts on the row the PRESS started on. Pressing one row,
//  dragging to another, and releasing there does nothing -- the standard
//  cancel gesture, and the reason the pressed row is remembered at all.
//
//  The pressed row is cleared FIRST, before any of the branches, so it cannot
//  be left set by an early exit and leak into the next click.
//
//  Which of the three actions fires is decided by sub-region: twisty, then
//  checkbox or label, then anything else is a selection. Ordering matters because the
//  twisty and checkbox both sit inside the row's own rect.
//
//  A twisty click on a childless node is consumed but does nothing, rather
//  than falling through to selection -- clicking where an expander would be is
//  not a request to select.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTreeView::OnLButtonUp (int x, int y, bool ctrl, bool shift)
{
    int   row      = HitTestRow (x, y);
    int   pressed  = m_pressedRow;
    bool  consumed = false;



    m_pressedRow = -1;

    // A release only counts on the row the press started on.
    if (row >= 0 && row == pressed)
    {
        if (HitTestTwisty (x, y, row))
        {
            const DxuiTreeNode * n = GetNodeAt (row);

            if (n != nullptr && CanExpand (*n))
            {
                SetRowExpanded (row, !n->expanded);
                consumed = true;
            }
        }
        else if (HitTestToggle (x, y, row))
        {
            ToggleRow (row);
            consumed = true;
        }
        else if ((ctrl || shift) && CanMark (row))
        {
            m_lastClickRow = -1;
            m_highlight    = m_preClickRow;
            consumed       = true;

            if (shift)
            {
                MarkTo (row);
            }
            else
            {
                ToggleMark (row);
            }
        }
        else if (ctrl && m_onCtrlClick && GetNodeAt (row) != nullptr)
        {
            m_lastClickRow = -1;
            m_highlight    = m_preClickRow;
            m_onCtrlClick (GetNodeAt (row)->id);
            consumed       = true;
        }
        else
        {
            ULONGLONG             nowMs = GetTickCount64();
            const DxuiTreeNode *  n     = GetNodeAt (row);
            bool                  twice = row == m_lastClickRow
                                          && (nowMs - m_lastClickMs) <= (ULONGLONG) DxuiSystemSettings::Instance().GetDoubleClickMs();

            //  A second click on the same row within the double-click time
            //  expands or collapses it, as in File Explorer.
            if (twice && n != nullptr && CanExpand (*n))
            {
                SetRowExpanded (row, !n->expanded);
            }
            else
            {
                SelectRow (row);
            }

            m_lastClickRow = twice ? -1 : row;
            m_lastClickMs  = nowMs;
            consumed       = true;
        }
    }

    return consumed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetRowExpanded
//
//  A row whose children were never fetched asks the provider once, keeps what
//  comes back, and marks itself loaded -- so an empty answer leaves a row with
//  no twisty rather than one that asks again on every click.
//
//  The node is looked up again by id after the rebuild, since fetching and
//  flattening move rows.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTreeView::SetRowExpanded (int flatRow, bool expanded)
{
    DxuiTreeNode *  n   = GetNodeAtMutable (flatRow);
    RowIds          ids = GetRowIds();
    std::wstring    id;



    if (n == nullptr || !CanExpand (*n) || n->expanded == expanded)
    {
        return false;
    }

    id = n->id;

    if (expanded && !n->childrenLoaded)
    {
        if (m_childProvider)
        {
            n->children = m_childProvider (n->id);
        }

        n->childrenLoaded = true;
    }

    n->expanded = expanded && !n->children.empty();

    //  Asked open with nothing under it yet, as a folder still being read
    //  is: it opens when ReplaceChildren brings its children, so one click
    //  does it.
    m_openWhenFilled = (expanded && n->children.empty()) ? id : (m_openWhenFilled == id ? std::wstring() : m_openWhenFilled);

    //  Rows below the node move, and the highlight, hover and press with them.
    RebuildFlatRows();
    RestoreRowIds (ids);

    if (m_onExpand)
    {
        m_onExpand (id, n->expanded);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MergeNodes
//
//  The fresh nodes set the order and what each row shows. A node that was
//  already there keeps whether it is open, and what was read under it -- merged
//  in turn where the fresh node brings children of its own. A node that was
//  read and had no children is read again when the fresh node has children to
//  read, as a storage card has once it opens. A node that is not in the fresh
//  set is gone, and whatever was under it with it.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTreeView::MergeNodes (std::vector<DxuiTreeNode> & current, std::vector<DxuiTreeNode> fresh)
{
    for (DxuiTreeNode & node : fresh)
    {
        auto  found = std::find_if (current.begin(), current.end(),
                                    [&] (const DxuiTreeNode & old) { return old.id == node.id; });

        if (found == current.end())
        {
            continue;
        }

        if (node.childrenLoaded)
        {
            std::vector<DxuiTreeNode>  children = std::move (node.children);

            node.children = std::move (found->children);
            MergeNodes (node.children, std::move (children));
        }
        else if (!found->childrenLoaded || !found->children.empty())
        {
            node.children       = std::move (found->children);
            node.childrenLoaded = found->childrenLoaded;
        }

        node.expanded = found->expanded && !node.children.empty();
    }

    current = std::move (fresh);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplaceChildren
//
//  Applies a change under one node on a row in place, as Explorer's
//  navigation pane does: rows elsewhere stay as they are, and the tree never
//  shows anything in between. Every row with the id is changed, since one
//  folder can have two rows, as a removable drive does at the top level and
//  under This PC.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTreeView::ReplaceChildren (const std::wstring & id, std::vector<DxuiTreeNode> children)
{
    std::vector<DxuiTreeNode *>  nodes;
    RowIds                       ids    = GetRowIds();
    bool                         opened = false;
    int                          row    = 0;



    for (row = 0; row < (int) m_flatRows.size() && !id.empty(); row++)
    {
        DxuiTreeNode *  n = GetNodeAtMutable (row);

        if (n != nullptr && n->id == id)
        {
            nodes.push_back (n);
        }
    }

    if (nodes.empty())
    {
        return false;
    }

    for (DxuiTreeNode * node : nodes)
    {
        MergeNodes (node->children, children);

        node->childrenLoaded = true;
        opened               = opened || (id == m_openWhenFilled && !node->children.empty());
        node->expanded       = (node->expanded || (id == m_openWhenFilled && !node->children.empty())) && !node->children.empty();
    }

    if (opened)
    {
        m_openWhenFilled.clear();
    }

    RebuildFlatRows();
    RestoreRowIds (ids);

    if (opened && m_onExpand)
    {
        m_onExpand (id, true);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReplaceRoots
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTreeView::ReplaceRoots (std::vector<DxuiTreeNode> roots)
{
    RowIds  ids = GetRowIds();



    MergeNodes (m_nodes, std::move (roots));

    RebuildFlatRows();
    RestoreRowIds (ids);

    std::erase_if (m_marked, [this] (const std::wstring & id) { return FindRowById (id) < 0; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  MapNodeIds
//
//  A divider has no id.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTreeView::MapNodeIds (std::vector<DxuiTreeNode> & nodes, const MapIdFn & map)
{
    std::erase_if (nodes, [&map] (DxuiTreeNode & node)
    {
        if (!node.id.empty())
        {
            node.id = map (node.id);

            if (node.id.empty())
            {
                return true;
            }
        }

        MapNodeIds (node.children, map);

        return false;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  MapIds
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTreeView::MapIds (const MapIdFn & map)
{
    RowIds                            ids   = GetRowIds();
    auto                              mapId = [&map] (std::wstring & id) { id = id.empty() ? id : map (id); };
    std::unordered_set<std::wstring>  marked;



    MapNodeIds (m_nodes, map);

    for (std::wstring & id : ids.highlight)
    {
        mapId (id);
    }

    mapId (ids.top);
    mapId (ids.hover);
    mapId (ids.pressed);
    mapId (ids.lastClick);
    mapId (m_openWhenFilled);
    mapId (m_markAnchor);

    for (const std::wstring & id : m_marked)
    {
        std::wstring  mapped = map (id);

        if (!mapped.empty())
        {
            marked.insert (mapped);
        }
    }

    m_marked = std::move (marked);

    RebuildFlatRows();
    RestoreRowIds (ids);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetRowIds
//
//  The rows the view keeps track of, by the nodes on them, since a change can
//  move every row. The highlight takes its ancestors too, nearest first, for
//  when the node itself goes.
//
////////////////////////////////////////////////////////////////////////////////

DxuiTreeView::RowIds DxuiTreeView::GetRowIds() const
{
    RowIds  ids;
    int     row = m_highlight;



    while (row >= 0)
    {
        const DxuiTreeNode *  node = GetNodeAt (row);

        if (node != nullptr)
        {
            ids.highlight.push_back (node->id);
        }

        row = GetParentRow (row);
    }

    ids.top       = GetRowId (m_topRow);
    ids.hover     = GetRowId (m_hoverRow);
    ids.pressed   = GetRowId (m_pressedRow);
    ids.lastClick = GetRowId (m_lastClickRow);

    return ids;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RestoreRowIds
//
//  The rows the ids are on now. The first row shown stays the same node, so
//  rows coming or going above it do not move what is on screen; when it has
//  gone, the view stays at the same place.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTreeView::RestoreRowIds (const RowIds & ids)
{
    int  top = FindRowById (ids.top);



    m_highlight = -1;

    for (const std::wstring & id : ids.highlight)
    {
        m_highlight = FindRowById (id);

        if (m_highlight >= 0)
        {
            break;
        }
    }

    m_hoverRow     = FindRowById (ids.hover);
    m_pressedRow   = FindRowById (ids.pressed);
    m_lastClickRow = FindRowById (ids.lastClick);

    SetTopRow ((top >= 0) ? top : m_topRow);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetRowId
//
//  The id of the node on the row, or none for a divider or no row at all.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiTreeView::GetRowId (int flatRow) const
{
    const DxuiTreeNode *  node = GetNodeAt (flatRow);



    return (node != nullptr) ? node->id : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SelectRow
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTreeView::SelectRow (int flatRow)
{
    const DxuiTreeNode *  n = GetNodeAt (flatRow);



    if (n == nullptr)
    {
        return;
    }

    ClearMarks (flatRow);

    m_highlight = flatRow;
    EnsureRowVisible (flatRow);

    if (m_onSelect)
    {
        m_onSelect (n->id);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SkipDividers
//
//  The nearest row from `flatRow` in the direction of `step` that is not a
//  divider, or the highlighted row when there is none that way.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiTreeView::SkipDividers (int flatRow, int step) const
{
    int  row = flatRow;



    while (row >= 0 && row < (int) m_flatRows.size() && m_flatRows[(size_t) row].divider)
    {
        row += step;
    }

    return (row >= 0 && row < (int) m_flatRows.size()) ? row : m_highlight;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindNodeRecursive
//
////////////////////////////////////////////////////////////////////////////////

const DxuiTreeNode * DxuiTreeView::FindNodeRecursive (const std::vector<DxuiTreeNode> & nodes, const std::wstring & id)
{
    const DxuiTreeNode *  found = nullptr;



    for (const DxuiTreeNode & node : nodes)
    {
        if (node.id == id)
        {
            return &node;
        }

        found = FindNodeRecursive (node.children, id);

        if (found != nullptr)
        {
            return found;
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindNodeById
//
//  Searches every loaded node, visible or not.
//
////////////////////////////////////////////////////////////////////////////////

const DxuiTreeNode * DxuiTreeView::FindNodeById (const std::wstring & id) const
{
    return id.empty() ? nullptr : FindNodeRecursive (m_nodes, id);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindRowById
//
//  The visible row showing a node, or -1 when it is not on screen.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiTreeView::FindRowById (const std::wstring & id) const
{
    int   i     = 0;
    auto  found = id.empty() ? m_rowById.end() : m_rowById.find (id);



    if (found != m_rowById.end())
    {
        const DxuiTreeNode *  n = GetNodeAt (found->second);

        if (n != nullptr && n->id == id)
        {
            return found->second;
        }
    }

    //  A node changed since the rows were flattened: look through them all.
    for (i = 0; i < (int) m_flatRows.size() && !id.empty(); ++i)
    {
        const DxuiTreeNode *  n = GetNodeAt (i);

        if (n != nullptr && n->id == id)
        {
            return i;
        }
    }

    return -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetHighlightedId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiTreeView::GetHighlightedId() const
{
    const DxuiTreeNode *  n = GetNodeAt (m_highlight);



    return (n != nullptr) ? n->id : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetParentRow
//
//  The nearest row above with a shallower depth, which in a flattened tree is
//  the parent; -1 for a root.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiTreeView::GetParentRow (int flatRow) const
{
    int  depth = 0;
    int  i     = 0;



    if (flatRow <= 0 || flatRow >= (int) m_flatRows.size())
    {
        return -1;
    }

    depth = m_flatRows[(size_t) flatRow].depth;

    for (i = flatRow - 1; i >= 0; --i)
    {
        if (m_flatRows[(size_t) i].depth < depth)
        {
            return i;
        }
    }

    return -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToggleRow
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTreeView::ToggleRow (int flatRow)
{
    DxuiTreeNode * n = nullptr;



    if (IsInteractive (flatRow))
    {
        n = GetNodeAtMutable (flatRow);
    }

    if (n != nullptr)
    {
        n->checked = !n->checked;

        if (m_toggle)
        {
            m_toggle (n->label, n->checked);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnKey
//
//  Keyboard navigation: the standard tree bindings.
//
//  Left and Right COLLAPSE and EXPAND rather than moving the highlight, which
//  is what every tree control does and what makes a keyboard user able to
//  reach a nested node at all. Up and Down move through the flat row list, so
//  they naturally traverse into and out of expanded subtrees without knowing
//  anything about depth.
//
//  Home and End go to the first and last rows, and Page Up and Page Down move
//  by one row less than the rows in view, as a list does.
//
//  The highlight is seeded to row 0 on the first key while focused, so a tree
//  that has never been clicked still responds to an arrow press instead of
//  requiring a mouse first.
//
//  Space and Enter toggle through the same ToggleRow the mouse uses, so the
//  interactivity rule -- only Optional nodes may be changed -- is enforced in
//  one place for both input paths.
//
//  Expanding or collapsing rebuilds the flat rows immediately, since every
//  index in play refers to that list.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTreeView::OnKey (WPARAM vk, bool shift)
{
    const DxuiTreeNode *  n        = nullptr;
    bool                  isActive = false;
    bool                  handled  = false;
    int                   parent   = -1;
    int                   last     = (int) m_flatRows.size() - 1;
    int                   page     = (std::max) (GetRowCap() - 1, 1);
    int                   next     = -1;



    isActive = m_enabled && m_focused && !m_flatRows.empty();

    if (isActive && m_highlight < 0)
    {
        m_highlight = 0;
    }

    if (isActive && shift && (vk == VK_UP || vk == VK_DOWN))
    {
        next = SkipDividers (std::clamp (m_highlight + (vk == VK_DOWN ? 1 : -1), 0, last), (vk == VK_DOWN) ? 1 : -1);
    }

    if (next >= 0 && next != m_highlight && CanMark (m_highlight) && CanMark (next))
    {
        MarkTo (next);
        handled = true;
    }
    else if (isActive)
    {
        handled = true;   // cleared by the default arm below

        switch (vk)
        {
            case VK_UP:
                if (m_highlight > 0) { SelectRow (SkipDividers (m_highlight - 1, -1)); }
                break;

            case VK_DOWN:
                if (m_highlight < (int) m_flatRows.size() - 1) { SelectRow (SkipDividers (m_highlight + 1, 1)); }
                break;

            case VK_HOME:
                SelectRow (SkipDividers (0, 1));
                break;

            case VK_END:
                SelectRow (SkipDividers (last, -1));
                break;

            case VK_PRIOR:
                SelectRow (SkipDividers ((std::max) (m_highlight - page, 0), -1));
                break;

            case VK_NEXT:
                SelectRow (SkipDividers ((std::min) (m_highlight + page, last), 1));
                break;

            case VK_RIGHT:
                n = GetNodeAt (m_highlight);
                if (n != nullptr && CanExpand (*n) && !n->expanded)
                {
                    SetRowExpanded (m_highlight, true);
                }

                break;

            case VK_LEFT:
                n      = GetNodeAt (m_highlight);
                parent = GetParentRow (m_highlight);

                if (n != nullptr && CanExpand (*n) && n->expanded)
                {
                    SetRowExpanded (m_highlight, false);
                }
                else if (parent >= 0)
                {
                    SelectRow (parent);
                }

                break;

            case VK_SPACE:
            case VK_RETURN:
                if (m_showCheckboxes)
                {
                    ToggleRow (m_highlight);
                }
                else if (vk == VK_RETURN)
                {
                    SelectRow (m_highlight);
                }

                break;

            default:
                handled = false;
                break;
        }
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::PaintChevron
//
//  Two strokes joined at a point, drawn rather than set from a font: Segoe
//  UI Symbol's chevron glyph sits below its line-box center on purpose, for
//  media-button contexts, and no font metric corrects it. Measured off
//  Explorer's navigation pane at 120 dpi on 2026-09-12: an outline chevron
//  about eleven pixels tall whose arms are three pixels thick.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTreeView::PaintChevron (IDxuiPainter & painter, float cx, float cy, float boxPx, float thick, bool isExpanded, uint32_t argb)
{
    float  armHalf = boxPx * 0.30f;
    //  Stop at the point: running the arms the full half crosses them, and
    //  the point thickens into a blob.
    int    steps   = (int) (armHalf - thick * 0.5f);
    int    s       = 0;



    for (s = 0; s <= steps; ++s)
    {
        if (isExpanded)
        {
            float  dy = cy - armHalf * 0.5f + (float) s;

            painter.FillRect (cx - armHalf + (float) s,         dy, thick, thick, argb);
            painter.FillRect (cx + armHalf - (float) s - thick, dy, thick, thick, argb);
        }
        else
        {
            float  dx = cx - armHalf * 0.5f + (float) s;

            painter.FillRect (dx, cy - armHalf + (float) s,         thick, thick, argb);
            painter.FillRect (dx, cy + armHalf - (float) s - thick, thick, thick, argb);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Paint
//
//  Draws every visible row: background, twisty, checkbox, and label.
//
//  Indentation comes from the flat row's own recorded DEPTH, so painting never
//  walks the tree -- the flat list already carries everything a row needs to
//  place itself.
//
//  Row x-positions are derived left to right (twisty, then checkbox, then
//  label) so the three regions cannot disagree with the hit tests, which
//  compute the same offsets the same way.
//
//  The twisty is drawn GEOMETRICALLY, as a triangle filled with one-pixel
//  scanlines, rather than with Segoe UI Symbol's chevron glyph. That glyph's
//  visual center sits below its line-box center -- deliberately, for
//  play-button contexts -- and no font metric corrects it, so a glyph chevron
//  always paints slightly low against the row. The proportions here (a base
//  spanning the full size, a shorter apex depth) make it read as a stubby
//  Fluent chevron rather than a tall play button.
//
//  The check mark IS a glyph, matching the standalone checkbox widget so the
//  two controls agree. An earlier version drew a filled inner square, which
//  read as a focus ring rather than a tick.
//
//  Interactivity -- Optional capability plus an enabled tree -- selects the
//  box, glyph, and text colors together, so a locked node reads as locked in
//  every part of the row instead of only in its label.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTreeView::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    uint32_t         s_kBoxIdle       = theme.ButtonIdle();
    uint32_t         s_kBoxLocked     = DxuiColor::ComputeTintForContrast (theme.Background(), 1.6f);
    uint32_t         s_kCheckGlyph    = theme.ButtonText();
    uint32_t         s_kCheckLocked   = theme.ForegroundDisabled();
    uint32_t         s_kTwistyArgb    = theme.ForegroundMuted();
    uint32_t         s_kTextIdle      = theme.Foreground();
    uint32_t         s_kTextDisabled  = theme.ForegroundDisabled();
    constexpr float  s_kCheckInset    = 3.0f;
    constexpr float  s_kTwistyHeight  = 8.0f;



    HRESULT  hr           = S_OK;
    int      i            = 0;
    int      first        = 0;
    int      last         = 0;
    float    contentW     = 0.0f;
    size_t   n            = m_flatRows.size();
    float    checkInset   = m_scaler.ToPxf (s_kCheckInset);
    float    fontDip      = m_scaler.ToPxf (m_fontDip);
    float    twistyHt     = m_scaler.ToPxf (s_kTwistyHeight);
    float    textGap      = m_scaler.ToPxf (4.0f);
    float    iconLead     = m_scaler.ToPxf (m_iconLeadDip);
    float    twistyPad    = m_scaler.ToPxf (4.0f);
    float    dividerInset = m_scaler.ToPxf (8.0f);
    float    dividerThick = (std::max) (1.0f, std::floor (m_scaler.ToPxf (1.0f)));
    float    labelW       = 0.0f;
    float    labelH       = 0.0f;
    float    painterAlpha = painter.GetGlobalAlpha();
    float    textAlpha    = text.GetGlobalAlpha();
    int      copyRow      = -1;
    POINT    copyAt       = {};



    //  The widest row sets how far the tree scrolls sideways, so it is
    //  measured before either scrollbar is sized. A row's right edge is its
    //  indent, twisty, checkbox, icon and label, laid out as they are drawn.
    //  A label is measured again only when it or the font size changes, so a
    //  tree of thousands of rows repaints without measuring each one.
    m_rowsExtentPx = 0;
    m_labelSpans.assign (m_flatRows.size(), POINT {});

    if (m_labelFontDip != fontDip)
    {
        m_labelWidths.clear();
        m_labelFontDip = fontDip;
    }

    m_labelWidths.resize (m_flatRows.size());

    for (const FlatRow & fr : m_flatRows)
    {
        const DxuiTreeNode  * node   = fr.divider ? nullptr : GetNodeAt ((int) (&fr - m_flatRows.data()));
        LabelWidth          & cached = m_labelWidths[(size_t) (&fr - m_flatRows.data())];
        float                 labelW = 0.0f;
        float                 labelH = 0.0f;
        float                 right  = 0.0f;

        if (node == nullptr)
        {
            continue;
        }

        hr = S_OK;

        if (!cached.measured || cached.label != node->label)
        {
            hr = text.MeasureString (node->label.c_str(), fontDip, DxuiTheme::kBodyFace, labelW, labelH);

            cached.label    = node->label;
            cached.width    = labelW;
            cached.measured = SUCCEEDED (hr);
        }

        labelW = cached.width;

        right = (float) (GetLeftPadPx() + fr.depth * m_indentPx + m_twistyPx + GetCheckboxWidthPx()) + iconLead + labelW + textGap;

        if (SUCCEEDED (hr) && HasIcon (*node))
        {
            right += m_scaler.ToPxf ((float) s_kIconDip) + m_scaler.ToPxf (m_iconGapDip);
        }

        m_rowsExtentPx = (std::max) (m_rowsExtentPx, SUCCEEDED (hr) ? (int) std::ceil (right) : 0);

        if (SUCCEEDED (hr))
        {
            m_labelSpans[(size_t) (&fr - m_flatRows.data())] = POINT { (LONG) std::floor ((float) (GetLeftPadPx() + fr.depth * m_indentPx + m_twistyPx + GetCheckboxWidthPx()) + iconLead),
                                                                       (LONG) std::ceil (right) };
        }
    }

    SetLeftPx (m_leftPx);

    //  Rows are clipped to the widget: a tree taller than its pane used to
    //  paint its lower rows over whatever sat below it.
    SyncVertScroll();

    contentW = (float) GetContentWidthPx();
    first    = m_topRow;
    last     = (int) (std::min) (n, (size_t) (m_topRow + GetRowCap() + 1));

    //  The pane is a content surface of its own, as Explorer's navigation
    //  pane is, rather than whatever the window painted behind it. Through
    //  the painter, like the rows that follow: the two renderers are separate
    //  draw orders, and a fill issued through the text renderer would land
    //  over everything the painter drew.
    painter.FillRect ((float) m_boundsDip.left, (float) m_boundsDip.top,
                      (float) (m_boundsDip.right - m_boundsDip.left),
                      (float) (m_boundsDip.bottom - m_boundsDip.top),
                      theme.ContentBackground());

    //  Clipped to the rows' own area, so a row half under a scrollbar does not
    //  draw beneath it.
    hr = text.PushClipRect ((float) m_boundsDip.left, (float) m_boundsDip.top,
                            (float) GetContentWidthPx(),
                            (float) GetContentHeightPx());
    IGNORE_RETURN_VALUE (hr, S_OK);

    //  The chevrons and check boxes are painted, so the painter is clipped as
    //  well: a row half below the pane drew its chevron under the tree.
    painter.PushClip ((float) m_boundsDip.left, (float) m_boundsDip.top, (float) GetContentWidthPx(), (float) GetContentHeightPx());

    //  One row, at its place; a shifted row is drawn with the painters'
    //  origin moved.
    auto  paintRow = [&] (int row, bool isCopy)
    {
        const FlatRow       & fr          = m_flatRows[(size_t) row];
        const DxuiTreeNode  * node        = GetNodeAt (row);
        float                 rowY        = (float) (m_boundsDip.top + (row - m_topRow) * m_rowHeightPx);
        float                 rowHeight   = (float) m_rowHeightPx;
        float                 twistyX     = (float) (m_boundsDip.left + GetLeftPadPx() + fr.depth * m_indentPx - m_leftPx);
        float                 checkboxX   = twistyX + (float) m_twistyPx;
        float                 textX       = checkboxX + (float) GetCheckboxWidthPx() + iconLead;
        bool                  hasChildren = false;
        uint32_t              boxColor    = 0;
        uint32_t              glyphCol    = 0;
        uint32_t              textCol     = 0;
        float                 outlinePx   = DxuiRowLook::GetOutlinePx (m_scaler.ToPxf (1.0f));
        DxuiRowLook           look        = DxuiRowLook::Resolve (theme, row == m_highlight || IsMarked (row), row == m_highlight, row == m_hoverRow, m_focused, IsFocusCueVisible());

        if (row == m_dropRow)
        {
            look      = DxuiRowLook::ResolveDropTarget (theme);
            outlinePx = DxuiRowLook::GetOutlinePx (m_scaler.ToPxf (DxuiRowLook::kDropOutlineDip));
        }

        //  The dragged copy is drawn as the selected row is.
        if (isCopy)
        {
            look = DxuiRowLook::Resolve (theme, true, true, false, true);
        }

        hasChildren = (node != nullptr) && CanExpand (*node);
        bool              interactive = (node != nullptr)
                                          && node->capabilityFlag == DxuiTreeCapabilityFlag::Optional
                                          && m_enabled;
        boxColor = interactive ? s_kBoxIdle : s_kBoxLocked;
        glyphCol = interactive ? s_kCheckGlyph : s_kCheckLocked;
        textCol = interactive ? s_kTextIdle : s_kTextDisabled;

        //  A node for something that is not there, a folder whose drive is
        //  away, is drawn in the disabled color, plainly apart from the rest.
        if (node != nullptr && node->dimmed && interactive)
        {
            textCol = s_kTextDisabled;
        }

        if (node != nullptr && node->secondary && !node->dimmed)
        {
            textCol = theme.ForegroundMuted();
        }

        //  A line between sections, as Explorer draws above This PC: across the
        //  middle of its row, inset from both sides.
        if (fr.divider)
        {
            painter.FillRect ((float) m_boundsDip.left + dividerInset, std::floor (rowY + rowHeight * 0.5f),
                              contentW - dividerInset * 2.0f, dividerThick, theme.Divider());
            return;
        }

        //  Square, as Explorer's are. The outline marks the row the keyboard
        //  acts on; without it the tree looks the same focused or not.
        if (look.fill != 0)
        {
            painter.FillRect ((float) m_boundsDip.left, rowY, contentW, rowHeight, look.fill);
        }

        if (look.edge != 0)
        {
            painter.OutlineRect ((float) m_boundsDip.left, rowY, contentW, rowHeight, outlinePx, look.edge);
        }

        if (hasChildren)
        {
            PaintChevron (painter, twistyX + (float) m_twistyPx * 0.5f, rowY + rowHeight * 0.5f, (float) m_checkboxPx,
                          (std::max) (m_scaler.ToPxf (1.5f), 1.0f), node->expanded, s_kTwistyArgb);
        }

        if (m_showCheckboxes)
        {
            painter.FillRoundedRect (checkboxX,
                                     rowY + (rowHeight - (float) m_checkboxPx) * 0.5f,
                                     (float) m_checkboxPx, (float) m_checkboxPx,
                                     m_scaler.ToPxf (DxuiTheme::kCornerRadiusDip), boxColor);
        }

        if (m_showCheckboxes && node != nullptr && node->checked)
        {
            // Real check-mark glyph, matching the standalone DxuiCheckbox
            // widget. Earlier impl drew a filled inner square which
            // read more like a focus ring than a tick.
            float  boxYPx = rowY + (rowHeight - (float) m_checkboxPx) * 0.5f;
            hr = text.DrawString (s_kpszCheckMark,
                                  checkboxX,
                                  boxYPx,
                                  (float) m_checkboxPx,
                                  (float) m_checkboxPx,
                                  glyphCol,
                                  (float) m_checkboxPx * 0.95f,
                                  L"Segoe UI Symbol",
                                  DxuiTextHAlign::Center,
                                  DxuiTextVAlign::Center);
            IGNORE_RETURN_VALUE (hr, S_OK);
        }

        if (node != nullptr && node->icon && !node->icon->bgraPremul.empty())
        {
            float  iconPx = m_scaler.ToPxf ((float) s_kIconDip);
            float  alpha  = text.GetGlobalAlpha();

            if (node->iconGhosted || node->dimmed)
            {
                text.SetGlobalAlpha (alpha * s_kGhostedIconAlpha);
            }

            //  A node with a warning is drawn as the warning sign in place of
            //  its icon: a badge over the icon was easy to miss at the tree's
            //  row height, and its amber was close to a folder's.
            if (node->iconWarning)
            {
                DxuiWarningBadge::Draw (text, textX, rowY + (rowHeight - iconPx) * 0.5f, iconPx, iconPx, theme.WarningAccent(), theme.WarningEdge(), theme.WarningMark());
            }
            else
            {
                hr = text.DrawIconBitmap (node->icon->bgraPremul.data(), node->icon->width, node->icon->height,
                                          textX, rowY + (rowHeight - iconPx) * 0.5f, iconPx, iconPx);
                IGNORE_RETURN_VALUE (hr, S_OK);
            }

            text.SetGlobalAlpha (alpha);

            if (node->iconBroken)
            {
                DxuiListIcons::PaintBrokenBadge (text, textX, rowY + (rowHeight - iconPx) * 0.5f, iconPx, m_scaler.ToPxf (DxuiListView::s_kBrokenBadgeMinDip));
            }


            if (node->iconActivity)
            {
                DxuiListIcons::PaintActivityDot (text, textX, rowY + (rowHeight - iconPx) * 0.5f, iconPx, theme.Accent(), theme.Background(), m_activityPulse);
            }

            textX += iconPx + m_scaler.ToPxf (m_iconGapDip);
        }

        if (node != nullptr && !node->iconGlyph.empty())
        {
            float  glyphPx = m_scaler.ToPxf ((float) s_kIconDip);

            hr = text.DrawString (node->iconGlyph.c_str(), textX, rowY, glyphPx, rowHeight, textCol, glyphPx * s_kGlyphEm,
                                  L"Segoe Fluent Icons", DxuiTextHAlign::Center, DxuiTextVAlign::Center);
            IGNORE_RETURN_VALUE (hr, S_OK);

            if (node->iconActivity)
            {
                DxuiListIcons::PaintActivityDot (text, textX, rowY + (rowHeight - glyphPx) * 0.5f, glyphPx, theme.Accent(), theme.Background(), m_activityPulse);
            }

            textX += glyphPx + m_scaler.ToPxf (m_iconGapDip);
        }

        float         labelRight = (float) m_boundsDip.left + contentW;
        std::wstring  label;

        //  A status dot at the row's right edge, which the label stops short of.
        if (node != nullptr && node->statusDot != 0 && m_dotColorFn)
        {
            float  dotRight = (float) m_boundsDip.left + contentW - m_scaler.ToPxf (s_kDotRightDip);
            float  dotPx    = DxuiStatusDot::GetDiameterPx (m_scaler);

            DxuiStatusDot::Draw (painter, m_scaler, dotRight - dotPx * 0.5f, rowY + rowHeight * 0.5f, m_dotColorFn (node->statusDot, theme));

            labelRight = dotRight - dotPx - m_scaler.ToPxf (s_kPinRightDip);
        }

        //  Explorer's pin: the filled head under the outline, which adds the
        //  needle, in the muted ink at the row's right.
        if (node != nullptr && node->pinned)
        {
            float  pinPx = m_scaler.ToPxf (s_kPinDip);
            float  pinX  = (float) m_boundsDip.left + contentW - m_scaler.ToPxf (s_kPinRightDip) - pinPx;

            float  alpha = text.GetGlobalAlpha();

            text.SetGlobalAlpha (alpha * s_kPinAlpha);

            for (LPCWSTR glyph : { s_kpszMdl2PinnedFill, s_kpszMdl2Pinned })
            {
                hr = text.DrawString (glyph, pinX, rowY, pinPx, rowHeight, theme.ForegroundMuted(), pinPx,
                                      L"Segoe Fluent Icons", DxuiTextHAlign::Center, DxuiTextVAlign::Center);
                IGNORE_RETURN_VALUE (hr, S_OK);
            }

            text.SetGlobalAlpha (alpha);

            labelRight = pinX;
        }

        //  The copy of several dragged rows has their count.
        int  badge = (isCopy && IsMarked (row)) ? (int) GetMarkedWith (node->id).size() : (node != nullptr) ? node->countBadge : 0;

        if (badge > 0)
        {
            labelRight = DxuiListIcons::PaintCountBadge (text, labelRight - m_scaler.ToPxf (s_kPinRightDip), rowY, rowHeight, badge, m_scaler.ToPxf (m_fontDip) * 0.85f, theme.Accent(), theme.Background());
        }

        //  A tree that doesn't scroll sideways cuts a long label with an
        //  ellipsis short of what is at the row's right, such as its dot.
        if (node != nullptr && !m_hScrollEnabled && m_labelWidths[(size_t) row].width > labelRight - textX - textGap)
        {
            label = DxuiTextElide::ToWidth (text, node->label, fontDip, DxuiTheme::kBodyFace, (std::max) (labelRight - textX - textGap, 0.0f), DxuiElide::Tail);
        }
        else if (node != nullptr)
        {
            label = node->label;
        }

        if (node != nullptr)
        {
            hr = text.DrawString (label.c_str(),
                                  textX,
                                  rowY,
                                  m_hScrollEnabled ? (std::max) (labelRight - textX, (float) m_rowsExtentPx) : labelRight - textX,
                                  rowHeight,
                                  textCol,
                                  fontDip,
                                  DxuiTheme::kBodyFace,
                                  DxuiTextHAlign::Left,
                                  DxuiTextVAlign::CenterOnCapHeight,
                                  DxuiFontWeight::Normal,
                                  false);   // a row is one line: a long name is cut off, never wrapped
            IGNORE_RETURN_VALUE (hr, S_OK);
        }
    };

    if (!IsSliding())
    {
        m_slideFrom.clear();
    }

    //  Rows on their way into view or out of it are drawn while they slide.
    if (!m_slideFrom.empty())
    {
        first = 0;
        last  = (int) n;
    }

    for (i = first; i < last; ++i)
    {
        POINT  shift    = GetSlideOffset (i);
        float  rowY     = (float) (GetRowOrigin (i).y + shift.y);
        bool   isShown  = rowY + (float) m_rowHeightPx > (float) m_boundsDip.top && rowY < (float) m_boundsDip.bottom;
        bool   isLifted = IsLifted (i);

        if (!isShown)
        {
            continue;
        }

        painter.SetOrigin ((float) shift.x, (float) shift.y);
        text.SetOrigin    ((float) shift.x, (float) shift.y);
        painter.SetGlobalAlpha (isLifted ? painterAlpha * s_kLiftedAlpha : painterAlpha);
        text.SetGlobalAlpha    (isLifted ? textAlpha    * s_kLiftedAlpha : textAlpha);

        paintRow (i, false);
    }

    //  The dragged row's copy, under the pointer where it was taken.
    copyRow = m_drag.isDragging ? FindRowById (m_drag.id) : -1;

    if (copyRow >= 0)
    {
        copyAt = GetRowOrigin (copyRow);

        painter.SetOrigin ((float) (m_drag.pointPx.x - m_drag.grabPx.x - copyAt.x), (float) (m_drag.pointPx.y - m_drag.grabPx.y - copyAt.y));
        text.SetOrigin    ((float) (m_drag.pointPx.x - m_drag.grabPx.x - copyAt.x), (float) (m_drag.pointPx.y - m_drag.grabPx.y - copyAt.y));
        painter.SetGlobalAlpha (painterAlpha * s_kDragCopyAlpha);
        text.SetGlobalAlpha    (textAlpha    * s_kDragCopyAlpha);

        paintRow (copyRow, true);
    }

    //  The tree is drawn in a window whose painters have no origin of their
    //  own: a popup's, which does, has no tree.
    painter.SetOrigin      (0.0f, 0.0f);
    text.SetOrigin         (0.0f, 0.0f);
    painter.SetGlobalAlpha (painterAlpha);
    text.SetGlobalAlpha    (textAlpha);

    hr = text.PopClipRect();
    IGNORE_RETURN_VALUE (hr, S_OK);

    painter.PopClip();

    if (IsScrollbarVisible())
    {
        m_vertScroll.Paint (painter, theme.ForegroundMuted());
    }

    if (IsHorzScrollbarVisible())
    {
        SyncHorzScroll();
        m_horzScroll.Paint (painter, theme.ForegroundMuted());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::Layout  (IDxuiControl override)
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTreeView::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    SetBounds   (boundsDip);
    ApplyScaler (scaler);

    //  A shorter tree can leave the view scrolled past its own last row.
    SetTopRow (m_topRow);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::GetRowCap
//
//  How many rows the tree can show at once.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiTreeView::GetRowCap() const
{
    int  height = GetContentHeightPx();



    return (m_rowHeightPx > 0) ? (std::max) (0, height / m_rowHeightPx) : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::GetMaxTopRow
//
////////////////////////////////////////////////////////////////////////////////

int DxuiTreeView::GetMaxTopRow() const
{
    return (std::max) (0, (int) m_flatRows.size() - GetRowCap());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::IsScrollbarVisible
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTreeView::IsScrollbarVisible() const
{
    return GetMaxTopRow() > 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::GetClippedLabelRect
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTreeView::GetClippedLabelRect (int flatRow, RECT & outRect) const
{
    int  pad   = m_scaler.ToPx (s_kLabelTipPadDip);
    int  rowY  = m_boundsDip.top + (flatRow - m_topRow) * m_rowHeightPx;
    int  left  = 0;
    int  right = 0;



    if (flatRow < 0 || flatRow >= (int) m_labelSpans.size() || m_labelSpans[(size_t) flatRow].y == 0 ||
        flatRow < m_topRow || rowY + m_rowHeightPx > m_boundsDip.top + GetContentHeightPx())
    {
        return false;
    }

    left  = m_boundsDip.left + m_labelSpans[(size_t) flatRow].x - m_leftPx;
    right = m_boundsDip.left + m_labelSpans[(size_t) flatRow].y - m_leftPx;

    if (right <= m_boundsDip.left + GetContentWidthPx())
    {
        return false;
    }

    //  A pixel past the row above and below, as Explorer's is.
    outRect = RECT { left - pad, rowY - 1, right, rowY + m_rowHeightPx + 1 };

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::GetLabelTextRect
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTreeView::GetLabelTextRect (int flatRow, RECT & outRect) const
{
    int                   rowY = m_boundsDip.top + (flatRow - m_topRow) * m_rowHeightPx;
    const DxuiTreeNode  * node = GetNodeAt (flatRow);
    int                   icon = 0;



    if (node == nullptr || flatRow >= (int) m_labelSpans.size() || m_labelSpans[(size_t) flatRow].y == 0 ||
        flatRow < m_topRow || rowY + m_rowHeightPx > m_boundsDip.top + GetContentHeightPx())
    {
        return false;
    }

    icon    = HasIcon (*node) ? (int) std::lround (m_scaler.ToPxf ((float) s_kIconDip) + m_scaler.ToPxf (m_iconGapDip)) : 0;
    outRect = RECT { m_boundsDip.left + m_labelSpans[(size_t) flatRow].x - m_leftPx + icon, rowY,
                     m_boundsDip.left + m_labelSpans[(size_t) flatRow].y - m_leftPx,        rowY + m_rowHeightPx };

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::GetLabelFill
//
//  Explorer's is a raised surface, as its menus are, not the row's hover.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DxuiTreeView::GetLabelFill (int flatRow, const IDxuiTheme & theme) const
{
    UNREFERENCED_PARAMETER (flatRow);

    return theme.BackgroundElevated() | 0xFF000000u;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::PaintLabel
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTreeView::PaintLabel (int flatRow, IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) const
{
    const DxuiTreeNode  * node   = GetNodeAt (flatRow);
    HRESULT               hr     = S_OK;
    float                 x      = (float) m_scaler.ToPx (s_kLabelTipPadDip);
    float                 rowH   = (float) m_rowHeightPx;
    float                 iconPx = m_scaler.ToPxf ((float) s_kIconDip);
    RECT                  box    = {};
    uint32_t              ink    = theme.Foreground();



    if (node == nullptr || !GetClippedLabelRect (flatRow, box))
    {
        return;
    }

    painter.OutlineRect (0.0f, 0.0f, (float) (box.right - box.left), (float) (box.bottom - box.top), 1.0f, theme.TooltipBorder());

    if (node->dimmed)
    {
        ink = theme.ForegroundMuted();
    }

    if (node->icon && !node->icon->bgraPremul.empty())
    {
        hr = text.DrawIconBitmap (node->icon->bgraPremul.data(), node->icon->width, node->icon->height,
                                  x, 1.0f + (rowH - iconPx) * 0.5f, iconPx, iconPx);
        IGNORE_RETURN_VALUE (hr, S_OK);

        x += iconPx + m_scaler.ToPxf (m_iconGapDip);
    }
    else if (!node->iconGlyph.empty())
    {
        hr = text.DrawString (node->iconGlyph.c_str(), x, 1.0f, iconPx, rowH, ink, iconPx * s_kGlyphEm,
                              L"Segoe Fluent Icons", DxuiTextHAlign::Center, DxuiTextVAlign::Center);
        IGNORE_RETURN_VALUE (hr, S_OK);

        x += iconPx + m_scaler.ToPxf (m_iconGapDip);
    }

    hr = text.DrawString (node->label.c_str(), x, 1.0f, (float) (box.right - box.left) - x, rowH, ink,
                          m_scaler.ToPxf (m_fontDip), DxuiTheme::kBodyFace,
                          DxuiTextHAlign::Left, DxuiTextVAlign::CenterOnCapHeight, DxuiFontWeight::Normal, false);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::GetContentWidthPx
//
////////////////////////////////////////////////////////////////////////////////

int DxuiTreeView::GetContentWidthPx() const
{
    int  width = m_boundsDip.right - m_boundsDip.left;



    return (std::max) (0, width - (IsScrollbarVisible() ? GetScrollbarWidthPx() : 0));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::SetTopRow
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTreeView::SetTopRow (int row)
{
    m_topRow = std::clamp (row, 0, GetMaxTopRow());

}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::EnsureRowVisible
//
//  Scrolls the least that brings the row into view, so a selection made by
//  keyboard or by the host does not disappear below the fold.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTreeView::EnsureRowVisible (int flatRow)
{
    int  cap = GetRowCap();



    if (flatRow < 0 || cap <= 0)
    {
        return;
    }

    if (flatRow < m_topRow)
    {
        SetTopRow (flatRow);
    }
    else if (flatRow >= m_topRow + cap)
    {
        SetTopRow (flatRow - cap + 1);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::SyncVertScroll
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTreeView::SyncVertScroll() const
{
    int             barW = GetScrollbarWidthPx();
    DxuiScrollInfo  info;



    //  The track is in the same coordinates the widget is laid out in, so the
    //  bar hit-tests the events the tree is handed without translating them.
    m_vertScroll.Configure (DxuiScrollbar::Orientation::Vertical, barW, barW, 1);
    m_vertScroll.SetTrack (RECT { m_boundsDip.right - barW, m_boundsDip.top, m_boundsDip.right, m_boundsDip.top + GetContentHeightPx() });

    info.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
    info.nMin  = 0;
    info.nMax  = (int) m_flatRows.size();
    info.nPage = GetRowCap();
    info.nPos  = m_topRow;
    m_vertScroll.SetScrollInfo (info);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::SyncHorzScroll
//
//  Along the bottom, stopping short of the vertical bar's column.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTreeView::SyncHorzScroll() const
{
    int             barW = GetScrollbarWidthPx();
    DxuiScrollInfo  info;



    m_horzScroll.Configure (DxuiScrollbar::Orientation::Horizontal, barW, barW, m_scaler.ToPx (s_kHorzStepDip));
    m_horzScroll.SetTrack (RECT { m_boundsDip.left, m_boundsDip.bottom - barW, m_boundsDip.left + GetContentWidthPx(), m_boundsDip.bottom });

    info.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
    info.nMin  = 0;
    info.nMax  = m_rowsExtentPx;
    info.nPage = GetContentWidthPx();
    info.nPos  = m_leftPx;
    m_horzScroll.SetScrollInfo (info);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::IsHorzScrollbarVisible
//
//  When the widest row is wider than the rows' width. That width excludes the
//  vertical bar's column only when the rows overflow the full height. Using
//  the row count instead would recurse, since the bottom bar reduces the row
//  count.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTreeView::IsHorzScrollbarVisible() const
{
    int   width      = m_boundsDip.right  - m_boundsDip.left;
    int   height     = m_boundsDip.bottom - m_boundsDip.top;
    bool  rowsFit    = m_rowHeightPx <= 0 || (int) m_flatRows.size() <= height / m_rowHeightPx;
    int   available  = width - (rowsFit ? 0 : GetScrollbarWidthPx());



    return m_hScrollEnabled && m_rowsExtentPx > available;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::GetContentHeightPx
//
////////////////////////////////////////////////////////////////////////////////

int DxuiTreeView::GetContentHeightPx() const
{
    int  height = m_boundsDip.bottom - m_boundsDip.top;



    return (std::max) (0, height - (IsHorzScrollbarVisible() ? GetScrollbarWidthPx() : 0));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::GetMaxLeftPx
//
////////////////////////////////////////////////////////////////////////////////

int DxuiTreeView::GetMaxLeftPx() const
{
    return IsHorzScrollbarVisible() ? (std::max) (0, m_rowsExtentPx - GetContentWidthPx()) : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::SetLeftPx
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTreeView::SetLeftPx (int px)
{
    m_leftPx = std::clamp (px, 0, GetMaxLeftPx());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::OnMouse
//
//  The IDxuiControl entry point: unpacks the event and forwards to the
//  per-gesture handlers, which take plain coordinates and are testable without
//  framework events.
//
//  A move only updates hover and is reported UNHANDLED, so passing the pointer
//  across the tree does not consume moves other widgets may want, unless a
//  row is being dragged.
//
//  A wheel turn scrolls the tree only when the pointer is over it. Otherwise a
//  pane beside it that is at the end of its range would scroll the tree.
//
//  The left button acts on rows. With a context menu set, a right-press
//  selects the row under it, and the window opens its menu on the release.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTreeView::OnMouse (const DxuiMouseEvent & ev)
{
    RECT  bounds   = GetBounds();
    bool  isInside = PtInRect (&bounds, ev.positionDip);
    bool  handled  = false;
    int   steps    = 0;
    int   row      = -1;



    if (HandleDragMouse (ev))
    {
        return true;
    }

    switch (ev.kind)
    {
    case DxuiMouseEventKind::Move:
        if (m_vertScroll.IsDragging())
        {
            handled = m_vertScroll.OnMouseMove (ev.positionDip.x, ev.positionDip.y);
            SetTopRow (m_vertScroll.GetScrollPos());
        }
        else if (m_horzScroll.IsDragging())
        {
            handled = m_horzScroll.OnMouseMove (ev.positionDip.x, ev.positionDip.y);
            SetLeftPx (m_horzScroll.GetScrollPos());
        }
        else
        {
            SetMouseHover (ev.positionDip.x, ev.positionDip.y);
        }

        break;
    case DxuiMouseEventKind::Down:
        if (ev.button == DxuiMouseButton::Left && IsScrollbarVisible()
                                               && m_vertScroll.HitTest (ev.positionDip.x, ev.positionDip.y))
        {
            handled = m_vertScroll.OnMouseDown (ev.positionDip.x, ev.positionDip.y);
            SetTopRow (m_vertScroll.GetScrollPos());
        }
        else if (ev.button == DxuiMouseButton::Left && IsOverHorzBar (POINT { ev.positionDip.x, ev.positionDip.y }))
        {
            SyncHorzScroll();
            handled = m_horzScroll.OnMouseDown (ev.positionDip.x, ev.positionDip.y);
            SetLeftPx (m_horzScroll.GetScrollPos());
        }
        else if (ev.button == DxuiMouseButton::Left)
        {
            handled = OnLButtonDown (ev.positionDip.x, ev.positionDip.y);
        }
        else if (ev.button == DxuiMouseButton::Right && m_contextMenu && m_enabled)
        {
            row = HitTestRow (ev.positionDip.x, ev.positionDip.y);

            if (row >= 0 && !m_flatRows[(size_t) row].divider)
            {
                //  Several selected rows stay selected for their menu.
                if (!IsMarked (row))
                {
                    SelectRow (row);
                }

                handled = true;
            }
        }

        break;
    case DxuiMouseEventKind::Up:
        if (m_vertScroll.IsDragging())
        {
            handled = m_vertScroll.OnMouseUp();
        }
        else if (m_horzScroll.IsDragging())
        {
            handled = m_horzScroll.OnMouseUp();
        }
        else if (ev.button == DxuiMouseButton::Left)
        {
            handled = OnLButtonUp (ev.positionDip.x, ev.positionDip.y, ev.ctrl, ev.shift);
        }

        break;
    case DxuiMouseEventKind::Wheel:
        //  A precision touchpad sends part notches, which add up until they
        //  move a whole row or pixel.
        if (isInside && !ev.wheelHorizontal && IsScrollbarVisible())
        {
            m_wheelRows += ev.wheelDelta * (float) s_kWheelRows;
            steps        = (int) m_wheelRows;
            m_wheelRows -= (float) steps;

            ScrollRows (-steps);
            handled = true;
        }
        else if (isInside && ev.wheelHorizontal && IsHorzScrollbarVisible())
        {
            m_wheelPx += ev.wheelDelta * (float) m_scaler.ToPx (s_kHorzStepDip);
            steps      = (int) m_wheelPx;
            m_wheelPx -= (float) steps;

            SetLeftPx (m_leftPx + steps);
            handled = true;
        }

        break;
    default:
        break;
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::OnKey  (IDxuiControl override)
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTreeView::OnKey (const DxuiKeyEvent & ev)
{
    bool  handled = false;



    if (ev.kind == DxuiKeyEventKind::Down && ev.vk == VK_ESCAPE && m_drag.isDragging)
    {
        CancelDrag();
        handled = true;
    }
    else if (ev.kind == DxuiKeyEventKind::Down)
    {
        handled = OnKey (ev.vk, ev.shift);
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::~DxuiTreeView
//
//  The slide timer is stopped with the tree.
//
////////////////////////////////////////////////////////////////////////////////

DxuiTreeView::~DxuiTreeView()
{
    if (m_hwnd != nullptr)
    {
        (void) KillTimer (m_hwnd, (UINT_PTR) this);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::SetDragHandlers
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTreeView::SetDragHandlers (CanDragFn canDrag, DropOnFn dropOn, DropFn drop)
{
    m_canDrag = std::move (canDrag);
    m_dropOn  = std::move (dropOn);
    m_drop    = std::move (drop);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::SetHwnd
//
//  The window repainted while rows slide.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTreeView::SetHwnd (HWND hwnd)
{
    if (m_hwnd != nullptr)
    {
        (void) KillTimer (m_hwnd, (UINT_PTR) this);
    }

    m_hwnd = hwnd;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::CancelDrag
//
//  The copy slides back to its row, and nothing moves.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTreeView::CancelDrag()
{
    if (m_drag.isDragging)
    {
        EndDrag (false);
    }

    m_drag.armedId.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::EndDrag
//
//  The dragged row slides from its copy, and the others from where they
//  are, to where the drop puts them. A drop on no row moves nothing.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTreeView::EndDrag (bool isDropped)
{
    std::wstring  id     = m_drag.id;
    std::wstring  target = (isDropped && m_dropRow >= 0) ? GetRowId (m_dropRow) : std::wstring();



    BeginRowSlides();

    m_drag    = DragState();
    m_dropRow = -1;

    if (!target.empty() && m_drop)
    {
        m_drop (id, target);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::HandleDragMouse
//
//  A press on a row that can be dragged arms a drag, and moving past the
//  system's drag distance picks the row up and selects it. While it is
//  dragged, the row it would land on is the drop row, and the tree scrolls
//  with the pointer near its top or bottom edge. The release drops it. The
//  press itself goes on to select as a click does.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTreeView::HandleDragMouse (const DxuiMouseEvent & ev)
{
    const DxuiTreeNode  * node      = nullptr;
    POINT                 point     = ev.positionDip;
    POINT                 origin    = {};
    int                   row       = -1;
    int                   edgePx    = m_rowHeightPx / 2;
    bool                  isFar     = false;
    bool                  isHandled = false;



    if (!m_canDrag)
    {
        return false;
    }

    switch (ev.kind)
    {
    case DxuiMouseEventKind::Down:
        //  A drag whose release never arrived ends here.
        if (m_drag.isDragging)
        {
            EndDrag (false);
        }

        m_drag.armedId.clear();
        node = (ev.button == DxuiMouseButton::Left && !IsOverScrollbar (point)) ? GetNodeAt (HitTestRow (point.x, point.y)) : nullptr;

        if (node != nullptr && m_canDrag (node->id))
        {
            m_drag.armedId = node->id;
            m_drag.pressPx = point;
        }

        break;

    case DxuiMouseEventKind::Move:
        isFar = std::abs (point.x - m_drag.pressPx.x) >= GetSystemMetrics (SM_CXDRAG)
                || std::abs (point.y - m_drag.pressPx.y) >= GetSystemMetrics (SM_CYDRAG);
        row   = FindRowById (m_drag.armedId);

        if (!m_drag.isDragging && !m_drag.armedId.empty() && ev.button == DxuiMouseButton::Left && isFar && row >= 0)
        {
            origin = GetRowOrigin (row);

            m_drag.id         = m_drag.armedId;
            m_drag.grabPx     = { m_drag.pressPx.x - origin.x, m_drag.pressPx.y - origin.y };
            m_drag.isDragging = true;
            m_pressedRow      = -1;

            //  Several rows stay selected, and the highlight goes back to where
            //  it was before the press.
            if (IsMarked (row))
            {
                m_highlight = m_preClickRow;
            }
            else
            {
                SelectRow (row);
            }
        }

        if (m_drag.isDragging)
        {
            m_drag.pointPx = point;

            if (point.y < m_boundsDip.top + edgePx)
            {
                ScrollRows (-1);
            }
            else if (point.y > m_boundsDip.top + GetContentHeightPx() - edgePx)
            {
                ScrollRows (1);
            }

            node      = GetNodeAt (HitTestRow (point.x, point.y));
            m_dropRow = (node != nullptr && m_dropOn) ? FindRowById (m_dropOn (m_drag.id, node->id)) : -1;
            isHandled = true;
        }

        break;

    case DxuiMouseEventKind::Up:
        if (ev.button == DxuiMouseButton::Left && m_drag.isDragging)
        {
            m_drag.pointPx = point;

            EndDrag (true);
            isHandled = true;
        }

        m_drag.armedId.clear();
        break;

    default:
        break;
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::GetCursorForPoint  (IDxuiControl override)
//
//  The no-drop cursor while a dragged row is over no place it can land.
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR DxuiTreeView::GetCursorForPoint (POINT clientPx) const
{
    (void) clientPx;

    return (m_drag.isDragging && m_dropRow < 0) ? IDC_NO : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::BeginRowSlides
//
//  Each row's place as it is drawn now, part way through an earlier slide
//  included, and the dragged row's copy for that row.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTreeView::BeginRowSlides()
{
    POINT  origin = {};
    POINT  shift  = {};



    if (!m_animationsEnabled)
    {
        m_slideFrom.clear();
        return;
    }

    std::unordered_map<std::wstring, POINT>  from;

    for (int row = 0; row < (int) m_flatRows.size(); row++)
    {
        origin = GetRowOrigin (row);
        shift  = GetSlideOffset (row);

        if (!m_flatRows[(size_t) row].divider)
        {
            from[GetRowId (row)] = POINT { origin.x + shift.x, origin.y + shift.y };
        }
    }

    if (m_drag.isDragging)
    {
        from[m_drag.id] = POINT { m_drag.pointPx.x - m_drag.grabPx.x, m_drag.pointPx.y - m_drag.grabPx.y };
    }

    m_slideFrom    = std::move (from);
    m_slideStartMs = GetNowMs();

    StartSlideTimer();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::IsSliding
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTreeView::IsSliding() const
{
    return !m_slideFrom.empty() && GetNowMs() - m_slideStartMs < s_kSlideMs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::GetSlideOffset
//
//  Eased out: quick at first, settling into place.
//
////////////////////////////////////////////////////////////////////////////////

POINT DxuiTreeView::GetSlideOffset (int flatRow) const
{
    POINT   offset   = {};
    POINT   origin   = {};
    float   progress = 0.0f;
    float   left     = 0.0f;



    if (m_slideFrom.empty() || flatRow < 0 || flatRow >= (int) m_flatRows.size() || !IsSliding())
    {
        return offset;
    }

    auto  found = m_slideFrom.find (GetRowId (flatRow));

    if (found == m_slideFrom.end())
    {
        return offset;
    }

    origin   = GetRowOrigin (flatRow);
    progress = std::clamp ((float) (GetNowMs() - m_slideStartMs) / (float) s_kSlideMs, 0.0f, 1.0f);
    left     = (1.0f - progress) * (1.0f - progress) * (1.0f - progress);
    offset   = { (LONG) std::lround ((float) (found->second.x - origin.x) * left),
                 (LONG) std::lround ((float) (found->second.y - origin.y) * left) };

    return offset;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::GetRowOrigin
//
//  The row's top left, at its place, in client pixels.
//
////////////////////////////////////////////////////////////////////////////////

POINT DxuiTreeView::GetRowOrigin (int flatRow) const
{
    return POINT { m_boundsDip.left, m_boundsDip.top + (flatRow - m_topRow) * m_rowHeightPx };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::IsLifted
//
//
//  The dragged row and the rows under it, or each of several that are
//  dragged.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTreeView::IsLifted (int flatRow) const
{
    bool  lifted = false;



    if (!m_drag.isDragging)
    {
        return false;
    }

    for (const std::wstring & id : GetMarkedWith (m_drag.id))
    {
        lifted = lifted || IsUnder (flatRow, id);
    }

    return lifted;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::IsUnder
//
//
//  Whether the row is the node's or one under it.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTreeView::IsUnder (int flatRow, const std::wstring & id) const
{
    int   top     = FindRowById (id);
    bool  isUnder = top >= 0 && flatRow == top;



    for (int row = top + 1; top >= 0 && !isUnder && row <= flatRow && row < (int) m_flatRows.size(); row++)
    {
        if (m_flatRows[(size_t) row].depth <= m_flatRows[(size_t) top].depth)
        {
            break;
        }

        isUnder = row == flatRow;
    }

    return isUnder;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::CanMark
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTreeView::CanMark (int flatRow) const
{
    const DxuiTreeNode  * node = GetNodeAt (flatRow);



    return node != nullptr && m_canMark && m_canMark (node->id);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::IsMarked
//
//
//  One of several selected rows. One row alone is the highlight.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTreeView::IsMarked (int flatRow) const
{
    const DxuiTreeNode  * node = GetNodeAt (flatRow);



    return node != nullptr && m_marked.size() > 1 && m_marked.contains (node->id);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::ClearMarks
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTreeView::ClearMarks (int anchorRow)
{
    m_marked.clear();
    m_markAnchor = GetRowId (anchorRow);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::ToggleMark
//
//
//  The first row added to the highlighted one makes both selected.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTreeView::ToggleMark (int flatRow)
{
    std::wstring  id = GetRowId (flatRow);



    if (m_marked.empty() && CanMark (m_highlight))
    {
        m_marked.insert (GetRowId (m_highlight));
    }

    if (m_marked.contains (id))
    {
        m_marked.erase (id);
    }
    else
    {
        m_marked.insert (id);
    }

    //  The last one left is selected as a click on it would.
    if (m_marked.size() == 1)
    {
        SelectRow (FindRowById (*m_marked.begin()));
    }

    m_markAnchor = id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::MarkTo
//
//
//  The rows from the anchor to this one that can be selected, and the
//  highlight moves here. With no anchor that can be, only this row.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTreeView::MarkTo (int flatRow)
{
    int           anchor = FindRowById (m_markAnchor);
    std::wstring  id     = GetRowId (flatRow);



    anchor = CanMark (anchor) ? anchor : flatRow;
    id     = GetRowId (anchor);

    SelectRow (flatRow);

    m_markAnchor = id;

    for (int row = (std::min) (anchor, flatRow); row <= (std::max) (anchor, flatRow); row++)
    {
        if (CanMark (row))
        {
            m_marked.insert (GetRowId (row));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::GetMarkedWith
//
//
//  A row that isn't in the tree anymore is left out.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> DxuiTreeView::GetMarkedWith (const std::wstring & id) const
{
    std::vector<std::wstring>  ids;



    if (!IsMarked (FindRowById (id)))
    {
        return { id };
    }

    for (int row = 0; row < (int) m_flatRows.size(); row++)
    {
        if (IsMarked (row))
        {
            ids.push_back (GetRowId (row));
        }
    }

    return ids;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::GetNowMs
//
////////////////////////////////////////////////////////////////////////////////

int64_t DxuiTreeView::GetNowMs() const
{
    return m_clock ? m_clock() : (int64_t) GetTickCount64();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::StartSlideTimer
//
//  A timer of the tree's, on its window, repaints it each frame until the
//  slides end. The window needs no timer of its own for them.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiTreeView::StartSlideTimer()
{
    if (m_hwnd != nullptr)
    {
        (void) SetTimer (m_hwnd, (UINT_PTR) this, s_kSlideFrameMs, &DxuiTreeView::OnSlideTimer);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::OnSlideTimer
//
//  The timer's id is the tree.
//
////////////////////////////////////////////////////////////////////////////////

void CALLBACK DxuiTreeView::OnSlideTimer (HWND hwnd, UINT msg, UINT_PTR id, DWORD timeMs)
{
    DxuiTreeView  * tree = reinterpret_cast<DxuiTreeView *> (id);



    (void) msg;
    (void) timeMs;

    (void) InvalidateRect (hwnd, nullptr, FALSE);

    if (!tree->IsSliding())
    {
        (void) KillTimer (hwnd, id);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::TryGetContextMenu  (IDxuiControl override)
//
//  A right-click asks for the node under it; the keyboard asks for the
//  selected node, scrolled into view, and the menu opens at the bottom left
//  of its label, or of its row before the label is measured.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTreeView::TryGetContextMenu (const DxuiContextMenuRequest & request, std::vector<DxuiPopupMenuItem> & outItems, POINT & outAt)
{
    int                   row  = request.isKeyboard ? m_highlight : HitTestRow (request.pointPx.x, request.pointPx.y);
    const DxuiTreeNode  * node = GetNodeAt (row);



    if (!m_contextMenu || !m_enabled || node == nullptr || m_flatRows[(size_t) row].divider)
    {
        return false;
    }

    outAt = request.pointPx;

    if (request.isKeyboard)
    {
        GetKeyboardMenuPoint (outAt);
    }

    outItems = m_contextMenu (node->id);

    return !outItems.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::GetKeyboardMenuPoint
//
//  The bottom left of the selected node's label, or of its row before the
//  label is measured.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiTreeView::GetKeyboardMenuPoint (POINT & outAt)
{
    int   row   = m_highlight;
    RECT  label = {};



    if (GetNodeAt (row) == nullptr)
    {
        return false;
    }

    EnsureRowVisible (row);

    outAt = { m_boundsDip.left + GetLeftPadPx(), m_boundsDip.top + (row - m_topRow + 1) * m_rowHeightPx };

    if (GetLabelTextRect (row, label))
    {
        outAt = { label.left, label.bottom };
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTreeView::GetScrollbarMenu
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiPopupMenuItem> DxuiTreeView::GetScrollbarMenu (POINT pt)
{
    m_vertScroll.SetOnScroll ([this] (int, int pos) { SetTopRow (pos); });
    m_horzScroll.SetOnScroll ([this] (int, int pos) { SetLeftPx (pos); });

    if (IsOverVertBar (pt))
    {
        SyncVertScroll();
        return m_vertScroll.BuildContextMenu (pt.x, pt.y);
    }

    if (IsOverHorzBar (pt))
    {
        SyncHorzScroll();
        return m_horzScroll.BuildContextMenu (pt.x, pt.y);
    }

    return {};
}
