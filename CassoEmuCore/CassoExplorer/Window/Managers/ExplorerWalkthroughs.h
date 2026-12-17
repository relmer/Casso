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
//  closes. Show later closes it without marking it seen, and it doesn't
//  open by itself again until the next window. A topic the user reaches while
//  a walkthrough is open, while the window is not in front, or before the
//  general walkthrough has opened, is queued. A step about a right-click
//  menu or a disk's preview starts with a drawn pointer clicking its way to
//  the sample disks, selecting one, and opening the menu.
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
    void  Start                 (ExplorerTopic topic, bool withIntro = false);
    void  ResetTopics           ();
    void  OnWindowClosing       ();

    bool  IsOpen        () const { return m_walkthrough.IsOpen(); }
    bool  IsSeen        (ExplorerTopic topic) const;
    bool  IsQueued      (ExplorerTopic topic) const;

    const DxuiWalkthrough  & GetWalkthrough () const { return m_walkthrough; }
    DxuiWalkthrough        & GetWalkthrough ()       { return m_walkthrough; }

    RECT  GetAreaRect   (int area) const;
    RECT  GetTipRect    (int area) const;

    void  Paint         (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme);
    bool  HandleMouse   (const DxuiMouseEvent & ev);
    bool  HandleKey     (const DxuiKeyEvent & ev);

    //  A step's demonstration: a drawn pointer moves to each target, hovers
    //  it, and clicks it, on the window's animation tick.
    bool  Tick          (int64_t nowMs);
    bool  WantsTick     () const { return !m_demo.empty() || (m_isMenuWanted && !m_isMenuBuilt); }

private:
    //  One move of the demonstration's pointer: where it goes, once that is
    //  on screen, and what a click there does. No click is a move alone.
    struct DemoAction
    {
        std::function<bool (POINT & outPoint)>  target;
        std::function<void ()>                  click;
        bool                                    isRightClick = false;
    };

    enum class DemoPhase { Move, Press, Settle };

    void  OnClosed                ();
    void  OnLater                 ();
    void  NoteDemoLeftAt          ();
    void  MarkSeen                ();
    void  OnStep                  (int area);
    void  ShowStepMenu            (IDxuiTextRenderer & text, const IDxuiTheme & theme);
    void  ScrollNodeIntoView      ();
    void  ShowSampleLink          (bool show);
    bool  IsDiskStep              () const;
    RECT  GetSampleLinkRect       () const;
    int   FindStepRow             () const;
    int   FindListRow             (const std::wstring & folder, const std::wstring & name) const;
    RECT  GetInspectorPreviewRect () const;
    bool  IsAllowed               (ExplorerTopic topic) const;

    void  BuildDemo               ();
    void  EndDemo                 (bool hidePointer);
    void  AdvanceDemo             ();
    void  NavigateToFolder        (const std::wstring & folder, const std::wstring & select);
    void  SelectListRow           (const std::wstring & folder, const std::wstring & name);
    bool  TryGetListRowPoint      (const std::wstring & folder, const std::wstring & name, POINT & outPoint);
    bool  TryGetTreeRowPoint      (const std::wstring & id, POINT & outPoint);
    bool  TryGetMenuRowPoint      (const wchar_t * prefix, POINT & outPoint) const;
    int   FindMenuRow             (const wchar_t * prefix) const;
    void  SendHover               (POINT point);
    void  PaintPointer            (IDxuiTextRenderer & text);

    std::shared_ptr<const DxuiIconImage>  GetAppIcon() const;

    ExplorerContext               & m_context;
    DxuiWalkthrough                 m_walkthrough;
    ExplorerTopic                   m_topic             = ExplorerTopic::General;
    std::vector<ExplorerTopic>      m_queue;
    std::set<ExplorerTopic>         m_later;
    DxuiPopupMenu                   m_stepMenu;
    ExplorerArea                    m_stepArea          = ExplorerArea::None;
    std::wstring                    m_stepPath;
    bool                            m_isMenuBuilt       = false;
    bool                            m_isMenuShown       = false;
    bool                            m_isSampleLinkShown = false;
    std::wstring                    m_sampleLinkId;
    bool                            m_isMenuWanted      = false;
    std::vector<DemoAction>         m_demo;
    size_t                          m_demoAt            = 0;
    DemoPhase                       m_phase             = DemoPhase::Move;
    int64_t                         m_phaseMs           = -1;
    int64_t                         m_waitMs            = -1;
    POINT                           m_from              = {};
    POINT                           m_pointer           = {};
    bool                            m_isPointerShown    = false;
    bool                            m_hasDemoed         = false;
    bool                            m_hasIntro          = false;
    bool                            m_isOnIntro         = false;
    std::wstring                    m_demoLeftAt;
    const IDxuiTheme              * m_theme             = nullptr;
};
