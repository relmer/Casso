#include "Pch.h"

#include "Debugger/DiskBreakpointMonitor.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBreakpointMonitor::Refresh
//
////////////////////////////////////////////////////////////////////////////////

void DiskBreakpointMonitor::Refresh()
{
    if (m_target.GetDiskBays() != m_bays)
    {
        MakeCards();
    }

    for (const std::unique_ptr<DiskCardMonitor> & card : m_cards)
    {
        card->Refresh();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBreakpointMonitor::MakeCards
//
//  After a machine switch, or at the first refresh.
//
////////////////////////////////////////////////////////////////////////////////

void DiskBreakpointMonitor::MakeCards()
{
    for (int bay : m_bays)
    {
        if (!m_isReplay)
        {
            m_target.SetDiskEventSink (bay, nullptr);
        }
    }

    m_cards.clear();
    m_bays = m_target.GetDiskBays();

    for (int bay : m_bays)
    {
        m_cards.push_back (std::make_unique<DiskCardMonitor> (m_table, m_target, bay));
        m_cards.back()->SetPaused (m_isPaused);
        m_cards.back()->SetNotice (m_notice);

        if (m_isReplay)
        {
            m_cards.back()->SetReplay();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBreakpointMonitor::Poll
//
////////////////////////////////////////////////////////////////////////////////

bool DiskBreakpointMonitor::Poll (const IDebugExpressionContext & context)
{
    bool  isStop = false;



    for (const std::unique_ptr<DiskCardMonitor> & card : m_cards)
    {
        isStop = card->Poll (context) || isStop;
    }

    return isStop;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBreakpointMonitor::HasStop
//
////////////////////////////////////////////////////////////////////////////////

bool DiskBreakpointMonitor::HasStop() const
{
    return std::ranges::any_of (m_cards, [] (const std::unique_ptr<DiskCardMonitor> & card) { return card->HasStop(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBreakpointMonitor::GetReport
//
//  For use after HasStop returns true.
//
////////////////////////////////////////////////////////////////////////////////

const DiskReport & DiskBreakpointMonitor::GetReport() const
{
    static const DiskReport  kNone;
    auto                     found = std::ranges::find_if (m_cards, [] (const std::unique_ptr<DiskCardMonitor> & card) { return card->HasStop(); });



    return (found != m_cards.end()) ? (*found)->GetReport() : kNone;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBreakpointMonitor::ClearStop
//
////////////////////////////////////////////////////////////////////////////////

void DiskBreakpointMonitor::ClearStop()
{
    for (const std::unique_ptr<DiskCardMonitor> & card : m_cards)
    {
        card->ClearStop();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBreakpointMonitor::SetPaused
//
////////////////////////////////////////////////////////////////////////////////

void DiskBreakpointMonitor::SetPaused (bool isPaused)
{
    m_isPaused = isPaused;

    for (const std::unique_ptr<DiskCardMonitor> & card : m_cards)
    {
        card->SetPaused (isPaused);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBreakpointMonitor::SetNotice
//
////////////////////////////////////////////////////////////////////////////////

void DiskBreakpointMonitor::SetNotice (NoticeFn notice)
{
    m_notice = std::move (notice);

    for (const std::unique_ptr<DiskCardMonitor> & card : m_cards)
    {
        card->SetNotice (m_notice);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBreakpointMonitor::IsArmed
//
////////////////////////////////////////////////////////////////////////////////

bool DiskBreakpointMonitor::IsArmed() const
{
    return std::ranges::any_of (m_cards, [] (const std::unique_ptr<DiskCardMonitor> & card) { return card->IsArmed(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBreakpointMonitor::GetSink
//
////////////////////////////////////////////////////////////////////////////////

IDisk2EventSink * DiskBreakpointMonitor::GetSink (int bay) const
{
    auto  found = std::ranges::find (m_bays, bay);



    return (found != m_bays.end()) ? m_cards[(size_t) (found - m_bays.begin())].get() : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBreakpointMonitor::SetReplay
//
////////////////////////////////////////////////////////////////////////////////

void DiskBreakpointMonitor::SetReplay()
{
    m_isReplay = true;

    for (const std::unique_ptr<DiskCardMonitor> & card : m_cards)
    {
        card->SetReplay();
    }
}
