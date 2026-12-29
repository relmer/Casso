#pragma once

#include "Pch.h"

#include "Debugger/Events/DebugLogDelta.h"
#include "Ui/Debugger/Panes/LogBlock.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LogGrouper
//
//  Which of a log's rows are one thing, such as the speaker toggles of a
//  tone, or an interrupt's request, its start and its end. The first row of
//  a group has its text in the list, and the rows after it are under it.
//
//  The rows of a group are found in order, each from the rows before it, so
//  newer rows never change which rows are in the list. They change only the
//  text of the first row of a group they are added to.
//
//  UI thread only.
//
////////////////////////////////////////////////////////////////////////////////

template <typename T>
class LogGrouper
{
public:
    using Row   = DebugLogRow<T>;
    using Rows  = std::vector<Row>;
    using Cells = std::vector<DxuiListView::Cell>;

    static constexpr size_t  kNone = SIZE_MAX;

    virtual ~LogGrouper() = default;

    //  Groups the rows before the machine's position `before` that aren't
    //  grouped yet. With `isRestart`, or fewer rows than earlier, every row is
    //  grouped again.
    void  Build (const Rows & rows, uint64_t before, bool isRestart)
    {
        size_t  earlier = 0;
        size_t  first   = 0;
        size_t  i       = 0;



        if (isRestart || rows.size() < m_first.size())
        {
            m_first.clear();
            m_next.clear();
            m_last.clear();
            m_counts.clear();
            m_changed.clear();
            m_hasGroups = false;
            Restart();
        }

        earlier = m_first.size();

        for (i = earlier; i < rows.size() && rows[i].position < before; i++)
        {
            m_first.push_back  (i);
            m_next.push_back   (kNone);
            m_last.push_back   (i);
            m_counts.push_back (1);

            if (rows[i].kind != DebugLogRowKind::Event)
            {
                EndGroups (rows[i].kind == DebugLogRowKind::Unavailable);
                continue;
            }

            first = FindGroup (rows, i);

            if (first == i)
            {
                continue;
            }

            m_first[i]             = first;
            m_next[m_last[first]]  = i;
            m_last[first]          = i;
            m_counts[first]++;
            m_hasGroups            = true;

            if (first < earlier && (m_changed.empty() || m_changed.back() != first))
            {
                m_changed.push_back (first);
            }
        }
    }

    size_t  GetFirst (size_t index) const { return (index < m_first.size()) ? m_first[index] : index; }
    bool    IsFirst  (size_t index) const { return GetFirst (index) == index; }
    size_t  GetNext  (size_t index) const { return (index < m_next.size()) ? m_next[index] : kNone; }

    //  The rows in the group a row is the first of, and the last of them.
    size_t  GetCount (size_t first) const { return (first < m_counts.size()) ? m_counts[first] : 1; }
    size_t  GetLast  (size_t first) const { return (first < m_last.size()) ? m_last[first] : first; }

    //  Whether any group has two rows or more.
    bool    HasGroups () const { return m_hasGroups; }

    //  The first rows of the groups that rows were added to since the last
    //  call, apart from groups that began since then.
    std::vector<size_t>  TakeChanged () { return std::exchange (m_changed, {}); }

    //  Whether a group's rows are listed once its first row opens. A group
    //  without that has everything in its first row.
    virtual bool  CanOpen       () const { return true; }

    //  What a row of an event has besides its text, whether or not it is under
    //  another row.
    virtual void  AddRowCells   (const Rows & rows, size_t index, Cells & out) const { (void) rows; (void) index; (void) out; }

    //  What the blocks or sectors of a row's bytes are on their disk, where the
    //  rows before it have that.
    virtual std::vector<LogBlock>  GetBlocks (const Rows & rows, size_t index) const { (void) rows; (void) index; return {}; }

    //  The text of a group of two rows or more, in the cells of its first row.
    virtual void  AddGroupCells (const Rows & rows, size_t first, Cells & out) const = 0;

protected:
    //  Drops everything found from earlier rows.
    virtual void    Restart   () = 0;

    //  A stretch that can't be rebuilt, a reset or a power cycle: no group
    //  goes on past it. What was found from the rows before a stretch that
    //  can't be rebuilt may not be so after it.
    virtual void    EndGroups (bool isUnknown) { (void) isUnknown; Restart(); }

    //  The text of a first row changed with no row added to its group.
    void            NoteChanged (size_t first) { m_changed.push_back (first); }

    //  The first row of the group the row is in, or `index` to begin one.
    virtual size_t  FindGroup (const Rows & rows, size_t index) = 0;

private:
    std::vector<size_t>  m_first;     // each row's group's first row
    std::vector<size_t>  m_next;      // the next row of its group, or kNone
    std::vector<size_t>  m_last;      // and at a first row, the group's last row
    std::vector<size_t>  m_counts;    // and the rows in the group
    std::vector<size_t>  m_changed;
    bool                 m_hasGroups = false;
};
