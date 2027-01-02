#pragma once

#include "Pch.h"

#include "Ui/Debugger/DebuggerWalkthroughTopics.h"

class DxuiDpiScaler;
class IDebuggerWalkthroughPrefs;
class IDxuiPainter;
class IDxuiTextRenderer;
class IDxuiTheme;
struct DxuiKeyEvent;
struct DxuiMouseEvent;





////////////////////////////////////////////////////////////////////////////////
//
//  IDebuggerWalkthroughHost
//
//  What the debugger's walkthroughs need from the window: an area's
//  rectangle, empty when the area isn't on screen; whether the machine has
//  nothing for a sample's panes, so the sample is put in them; whether the
//  machine has banked memory, which the heat map's Bank card is for; a step's
//  sample put in, or the machine's data again with None; a pane brought to the
//  front of its tabs and the front tabs put back; a step's demonstration
//  run, and the window put back after it; whether a walkthrough may open
//  now; a repaint; and the debugger's icon for the welcome card.
//
////////////////////////////////////////////////////////////////////////////////

class IDebuggerWalkthroughHost
{
public:
    virtual ~IDebuggerWalkthroughHost() = default;

    virtual RECT  GetWalkthroughAreaRect  (DebuggerArea area) = 0;
    virtual bool  NeedsWalkthroughSample  (DebuggerSample sample) = 0;
    virtual bool  HasWalkthroughBanks     () = 0;
    virtual void  SetWalkthroughSample    (DebuggerSample sample) = 0;
    virtual void  BringWalkthroughArea    (DebuggerArea area) = 0;
    virtual void  RestoreWalkthroughTabs  () = 0;
    virtual void  RunWalkthroughDemo      (DebuggerDemo demo) = 0;
    virtual void  EndWalkthroughDemo      () = 0;
    virtual bool  CanOpenWalkthrough      () = 0;
    virtual void  RepaintWalkthrough      () = 0;

    virtual std::shared_ptr<const DxuiIconImage>  GetWalkthroughIcon () = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWalkthroughs
//
//  The debugger's walkthroughs (FR-431 to FR-438): the general one the first
//  time the window opens, after the welcome card; each topic's the first
//  time the user reaches its feature, with walkthroughs turned on; and any
//  topic from Help > Walkthroughs, once the machine is paused. A topic is
//  marked seen when its walkthrough closes. Show later closes it without
//  marking it seen, and it doesn't open by itself again in this window. A
//  topic reached before the general walkthrough has opened waits in a
//  queue; one reached while the machine runs or a walkthrough is open
//  doesn't count. The window paints the
//  walkthrough and routes input to it through DxuiWindow::SetWalkthrough.
//
////////////////////////////////////////////////////////////////////////////////

class DebuggerWalkthroughs
{
public:
    DebuggerWalkthroughs (IDebuggerWalkthroughHost & host, IDebuggerWalkthroughPrefs * prefs);

    void  OnWindowShown   ();
    void  NoteReached     (DebuggerTopic topic);
    void  OpenQueued      ();
    void  Request         (DebuggerTopic topic);
    void  Start           (DebuggerTopic topic, bool withIntro = false);
    void  ResetTopics     ();
    void  OnWindowClosing ();

    bool  IsOpen        () const { return m_walkthrough.IsOpen(); }
    bool  IsSeen        (DebuggerTopic topic) const;
    bool  IsQueued      (DebuggerTopic topic) const;
    bool  IsAllowed     (DebuggerTopic topic) const;

    DebuggerTopic            GetTopic       () const { return m_topic; }
    const DxuiWalkthrough  & GetWalkthrough () const { return m_walkthrough; }
    DxuiWalkthrough        & GetWalkthrough ()       { return m_walkthrough; }

private:
    void                                     AddSampleNote (DebuggerTopic topic, std::vector<DxuiWalkthroughStep> & steps);
    void                                     OnClosed      ();
    void                                     OnLater       ();
    void                                     OnStep        (int area);
    const DebuggerWalkthroughTopics::Step  * GetShownStep  () const;
    DebuggerDemo                             GetStepDemo   () const;
    void                                     MarkSeen      ();

    IDebuggerWalkthroughHost   & m_host;
    IDebuggerWalkthroughPrefs  * m_prefs       = nullptr;
    DxuiWalkthrough              m_walkthrough;
    DebuggerTopic                m_topic       = DebuggerTopic::General;
    std::vector<DebuggerTopic>   m_queue;
    std::optional<DebuggerTopic> m_requested;    // chosen from the Help menu while the machine ran
    std::set<DebuggerTopic>      m_later;
    std::set<DebuggerTopic>      m_covered;      // topics whose steps the general walkthrough has shown
    bool                         m_hasIntro    = false;
    bool                         m_isOnIntro   = false;

    //  The topic's steps that are for this machine.
    std::vector<DebuggerWalkthroughTopics::Step>  m_steps;
};
