#include "Pch.h"

#include "Ui/Debugger/DebuggerWalkthroughs.h"
#include "Ui/Debugger/IDebuggerWalkthroughPrefs.h"





static constexpr LPCWSTR  s_kpszSampleNote = L"\n\n(sample program shown)";





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWalkthroughs::DebuggerWalkthroughs
//
////////////////////////////////////////////////////////////////////////////////

DebuggerWalkthroughs::DebuggerWalkthroughs (IDebuggerWalkthroughHost & host, IDebuggerWalkthroughPrefs * prefs) :
    m_host  (host),
    m_prefs (prefs)
{
    m_walkthrough.SetAreaSource ([this] (int area) { return m_host.GetWalkthroughAreaRect (static_cast<DebuggerArea> (area)); });
    m_walkthrough.SetOnClosed   ([this] (bool)     { OnClosed(); });
    m_walkthrough.SetOnLater    ([this] ()         { OnLater();  });
    m_walkthrough.SetOnStep     ([this] (int area) { OnStep (area); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWalkthroughs::OnWindowShown
//
//  The general walkthrough, the first time the machine is paused with the
//  window shown (FR-431).
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWalkthroughs::OnWindowShown()
{
    NoteReached (DebuggerTopic::General);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWalkthroughs::NoteReached
//
//  A topic's walkthrough opens the first time the user reaches its feature
//  (FR-433). Only the general walkthrough opens with walkthroughs turned
//  off, and none opens without prefs to mark it seen in. A topic put off
//  with Show later doesn't open by itself again in this window. A feature
//  reached while the machine runs or a walkthrough is open doesn't count, so
//  no walkthrough opens later out of nowhere (FR-435).
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWalkthroughs::NoteReached (DebuggerTopic topic)
{
    if (m_prefs == nullptr || IsSeen (topic) || IsQueued (topic) || !IsAllowed (topic) || m_later.contains (topic))
    {
        return;
    }

    //  A pane a walkthrough brings up doesn't count as reached, and neither
    //  does a click while the machine runs.
    if (topic != DebuggerTopic::General && (IsOpen() || !m_host.CanOpenWalkthrough()))
    {
        return;
    }

    m_queue.push_back (topic);
    OpenQueued();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWalkthroughs::OpenQueued
//
//  A topic chosen from Help > Walkthroughs, once the machine is paused;
//  else the first queued topic that can open, once the machine is paused and
//  no walkthrough or dialog is open (FR-435). A topic seen, turned off, or
//  put off in the meantime is dropped, and any other topic stays queued
//  until the general walkthrough is seen or put off.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWalkthroughs::OpenQueued()
{
    auto  entry = m_queue.begin();



    if (IsOpen() || !m_host.CanOpenWalkthrough())
    {
        return;
    }

    if (m_requested.has_value())
    {
        Start (*m_requested);
        m_requested.reset();
        return;
    }

    while (entry != m_queue.end())
    {
        DebuggerTopic  topic = *entry;

        if (IsSeen (topic) || !IsAllowed (topic) || m_later.contains (topic))
        {
            entry = m_queue.erase (entry);
        }
        else if (topic != DebuggerTopic::General && !IsSeen (DebuggerTopic::General) && !m_later.contains (DebuggerTopic::General))
        {
            ++entry;
        }
        else
        {
            m_queue.erase (entry);
            Start (topic, topic == DebuggerTopic::General);
            break;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWalkthroughs::Request
//
//  A topic chosen from Help > Walkthroughs opens now while the machine is
//  paused, or else once it is (FR-434).
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWalkthroughs::Request (DebuggerTopic topic)
{
    if (m_host.CanOpenWalkthrough())
    {
        m_requested.reset();
        Start (topic);
        return;
    }

    m_requested = topic;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWalkthroughs::Start
//
//  A topic's walkthrough from its first step, after the welcome card if
//  withIntro is set (FR-437). An open one is replaced, and its topic is
//  seen. A machine with no banked memory has nothing to choose in the heat
//  map's Bank drop-down, so it doesn't get that card.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWalkthroughs::Start (DebuggerTopic topic, bool withIntro)
{
    std::span<const DebuggerWalkthroughTopics::Step>  all      = DebuggerWalkthroughTopics::GetTopic (topic).steps;
    std::vector<DebuggerWalkthroughTopics::Step>      chosen;
    std::vector<DxuiWalkthroughStep>                  steps;
    bool                                              hasBanks = m_host.HasWalkthroughBanks();



    std::ranges::copy_if (all, std::back_inserter (chosen), [hasBanks] (const DebuggerWalkthroughTopics::Step & step)
    {
        return hasBanks || step.area != DebuggerArea::HeatMapBank;
    });

    steps = DebuggerWalkthroughTopics::BuildSteps (chosen);

    AddSampleNote (topic, steps);

    if (withIntro)
    {
        steps.insert (steps.begin(), DebuggerWalkthroughTopics::BuildIntro());
        steps.front().icon = m_host.GetWalkthroughIcon();
    }

    if (IsOpen())
    {
        MarkSeen();
        m_host.RestoreWalkthroughTabs();
    }

    m_topic     = topic;
    m_steps     = std::move (chosen);
    m_hasIntro  = withIntro;
    m_isOnIntro = withIntro;
    m_walkthrough.Open (std::move (steps));
    m_host.RepaintWalkthrough();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWalkthroughs::AddSampleNote
//
//  The first card over a sample program ends with a note about it. With a
//  program of the user's loaded there is no sample and no note. The profile's
//  sample is always used, and its card's text covers it.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWalkthroughs::AddSampleNote (DebuggerTopic topic, std::vector<DxuiWalkthroughStep> & steps)
{
    for (DxuiWalkthroughStep & step : steps)
    {
        DebuggerArea    area   = (step.area == DxuiWalkthroughStep::kNoArea) ? DebuggerArea::None : static_cast<DebuggerArea> (step.area);
        DebuggerSample  sample = DebuggerWalkthroughTopics::GetSample (topic, area);

        if (sample == DebuggerSample::None || sample == DebuggerSample::Profile)
        {
            continue;
        }

        if (m_host.NeedsWalkthroughSample (sample))
        {
            step.body += s_kpszSampleNote;
        }

        break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWalkthroughs::ResetTopics
//
//  Every topic but the general one unseen, so each opens again the next time
//  the user reaches its feature (FR-436).
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWalkthroughs::ResetTopics()
{
    bool  isGeneralSeen = IsSeen (DebuggerTopic::General);



    if (m_prefs == nullptr)
    {
        return;
    }

    m_prefs->ClearWalkthroughsSeen();
    m_later.clear();

    if (isGeneralSeen)
    {
        m_prefs->MarkWalkthroughSeen (DebuggerWalkthroughTopics::GetTopic (DebuggerTopic::General).key);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWalkthroughs::OnWindowClosing
//
//  An open walkthrough's topic is seen when its window closes, and what the
//  walkthrough changed is put back before the window saves its layout.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWalkthroughs::OnWindowClosing()
{
    if (IsOpen())
    {
        m_host.EndWalkthroughDemo();
        m_host.RestoreWalkthroughTabs();
        MarkSeen();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWalkthroughs::IsSeen
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWalkthroughs::IsSeen (DebuggerTopic topic) const
{
    return m_prefs != nullptr && m_prefs->IsWalkthroughSeen (DebuggerWalkthroughTopics::GetTopic (topic).key);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWalkthroughs::IsQueued
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWalkthroughs::IsQueued (DebuggerTopic topic) const
{
    return std::ranges::find (m_queue, topic) != m_queue.end();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWalkthroughs::IsAllowed
//
//  Whether a topic opens by itself: none with WalkthroughOptOut set.
//  Otherwise the general one always, the others with walkthroughs turned on.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerWalkthroughs::IsAllowed (DebuggerTopic topic) const
{
    return m_prefs != nullptr && !m_prefs->AreWalkthroughsOff() && (topic == DebuggerTopic::General || m_prefs->IsAutoWalkthroughs());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWalkthroughs::OnClosed
//
//  A closed walkthrough's topic is seen, whether or not it was read to the
//  end, the panes it brought to the front go back behind the tabs that were
//  there (FR-432), and the next queued topic opens.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWalkthroughs::OnClosed()
{
    MarkSeen();

    //  No thanks on the welcome card turns off every walkthrough that would
    //  open by itself (FR-437).
    if (m_isOnIntro && m_prefs != nullptr)
    {
        m_prefs->SetAutoWalkthroughs (false);
        m_queue.clear();
    }

    m_isOnIntro = false;
    m_host.RestoreWalkthroughTabs();
    m_host.RepaintWalkthrough();

    OpenQueued();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWalkthroughs::OnLater
//
//  Show later (FR-438): the topic stays unseen in the prefs, so it opens
//  again in the next window, and the next queued topic opens.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWalkthroughs::OnLater()
{
    m_later.insert (m_topic);
    m_covered.clear();
    m_isOnIntro = false;
    m_host.RestoreWalkthroughTabs();
    m_host.RepaintWalkthrough();

    OpenQueued();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWalkthroughs::OnStep
//
//  The step's pane comes to the front of its tabs (FR-432), and its
//  demonstration runs; a step without one, or the walkthrough closing, puts
//  the window back.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWalkthroughs::OnStep (int area)
{
    const DebuggerWalkthroughTopics::Step  * step = GetShownStep();



    if (m_walkthrough.IsOpen())
    {
        m_isOnIntro = m_hasIntro && m_walkthrough.GetStep() == 0;
    }

    if (step != nullptr && step->topic != m_topic && step->topic != DebuggerTopic::General)
    {
        m_covered.insert (step->topic);
    }

    m_host.SetWalkthroughSample ((step != nullptr) ? DebuggerWalkthroughTopics::GetSample (m_topic, step->area) : DebuggerSample::None);
    m_host.BringWalkthroughArea ((area != DxuiWalkthroughStep::kNoArea) ? static_cast<DebuggerArea> (area) : DebuggerArea::None);

    if (GetStepDemo() == DebuggerDemo::None)
    {
        m_host.EndWalkthroughDemo();
    }
    else
    {
        m_host.RunWalkthroughDemo (GetStepDemo());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWalkthroughs::GetStepDemo
//
//  The demonstration of the step on screen; none on the welcome card and
//  once the walkthrough closes.
//
////////////////////////////////////////////////////////////////////////////////

DebuggerDemo DebuggerWalkthroughs::GetStepDemo() const
{
    const DebuggerWalkthroughTopics::Step  * step = GetShownStep();



    return (step != nullptr) ? step->demo : DebuggerDemo::None;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWalkthroughs::GetShownStep
//
//  The step on screen; none on the welcome card and once the walkthrough
//  closes.
//
////////////////////////////////////////////////////////////////////////////////

const DebuggerWalkthroughTopics::Step * DebuggerWalkthroughs::GetShownStep() const
{
    int  index = m_walkthrough.GetStep() - (m_hasIntro ? 1 : 0);



    if (!m_walkthrough.IsOpen() || index < 0 || index >= (int) m_steps.size())
    {
        return nullptr;
    }

    return &m_steps[(size_t) index];
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWalkthroughs::MarkSeen
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWalkthroughs::MarkSeen()
{
    if (m_prefs != nullptr)
    {
        m_prefs->MarkWalkthroughSeen (DebuggerWalkthroughTopics::GetTopic (m_topic).key);

        //  A topic whose steps were on the general walkthrough's cards
        //  doesn't open again to repeat them.
        for (DebuggerTopic covered : m_covered)
        {
            m_prefs->MarkWalkthroughSeen (DebuggerWalkthroughTopics::GetTopic (covered).key);
        }
    }

    m_covered.clear();
}
