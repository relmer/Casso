#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/ExplorerWalkthroughTopics.h"


struct ExplorerContext;





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughs
//
//  Casso Explorer's walkthroughs: the general one on the first launch, each
//  topic's the first time the user reaches its feature, and any topic from
//  Help > Walkthroughs. A topic is marked seen in the prefs when its walkthrough
//  closes. A topic the user reaches while a walkthrough is open, while the
//  window is not in front, or before the general walkthrough has opened,
//  is queued.
//
////////////////////////////////////////////////////////////////////////////////

class ExplorerWalkthroughs
{
public:
    explicit ExplorerWalkthroughs (ExplorerContext & context);

    void  OnWindowShown         ();
    void  NoteReached           (ExplorerTopic topic);
    void  HandleLocationChanged ();
    void  OpenQueued            ();
    void  Start                 (ExplorerTopic topic);
    void  ResetTopics           ();
    void  OnWindowClosing       ();

    bool  IsOpen        () const { return m_walkthrough.IsOpen(); }
    bool  IsSeen        (ExplorerTopic topic) const;
    bool  IsQueued      (ExplorerTopic topic) const;

    const DxuiWalkthrough  & GetWalkthrough () const { return m_walkthrough; }
    DxuiWalkthrough        & GetWalkthrough ()       { return m_walkthrough; }

    RECT  GetAreaRect   (int area) const;

    void  Paint         (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme);
    bool  HandleMouse   (const DxuiMouseEvent & ev);
    bool  HandleKey     (const DxuiKeyEvent & ev);

private:
    void  OnClosed      ();
    void  MarkSeen      ();
    bool  IsAllowed     (ExplorerTopic topic) const;

    ExplorerContext             & m_context;
    DxuiWalkthrough               m_walkthrough;
    ExplorerTopic                 m_topic = ExplorerTopic::General;
    std::vector<ExplorerTopic>    m_queue;
};
