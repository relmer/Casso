#pragma once

#include "Pch.h"

#include "Debugger/DiskCardMonitor.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBreakpointMonitor
//
//  The disk breakpoints of every Disk II card in the machine: a
//  DiskCardMonitor for each, the main card's first. A stop is the first
//  card's that has one.
//
////////////////////////////////////////////////////////////////////////////////

class DiskBreakpointMonitor
{
public:
    using NoticeFn = std::function<void (const std::string &)>;

    static constexpr uint64_t  kMaxStepCycles = DiskCardMonitor::kMaxStepCycles;

    DiskBreakpointMonitor (BreakpointTable & table, IDebugTarget & target) : m_table (table), m_target (target) {}

    //  Follows the machine's cards and the table's disk entries.
    void  Refresh();

    //  At an instruction boundary: true when a disk entry stops. Every
    //  matching entry counts its hit.
    bool  Poll (const IDebugExpressionContext & context);

    bool                 HasStop   () const;
    const DiskReport &   GetReport () const;
    void                 ClearStop ();

    void  SetPaused (bool isPaused);
    void  SetNotice (NoticeFn notice);

    bool  IsArmed() const;

    //  The listener for the card in a bay; null for a bay without a card.
    IDisk2EventSink *  GetSink (int bay) const;

    //  For a replay's stop test (DiskCardMonitor::SetReplay).
    void  SetReplay();

private:
    void  MakeCards ();

    BreakpointTable                                 & m_table;
    IDebugTarget                                    & m_target;
    std::vector<int>                                  m_bays;
    std::vector<std::unique_ptr<DiskCardMonitor>>     m_cards;      // one for each of m_bays
    NoticeFn                                          m_notice;
    bool                                              m_isPaused = false;
    bool                                              m_isReplay = false;
};
