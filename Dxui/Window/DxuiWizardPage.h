#pragma once

#include "Pch.h"
#include "Window/DxuiPropertyPage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWizardPage
//
//  One page of a DxuiWizard. The wizard calls OnEnter each time the page
//  becomes the current page, OnNext on Next or Finish (false stays on the
//  page), and OnBack before the previous page opens. GetNextPage gives the
//  page index Next goes to: -1 for the page after this one in registration
//  order, or kFinishPage when this is the last page. GetStep gives the row
//  of the wizard's step list that the page marks.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiWizardPage : public DxuiPropertyPage
{
public:
    static constexpr int  kFinishPage  = -2;
    static constexpr int  kNextInOrder = -1;

    explicit DxuiWizardPage (std::wstring title) : DxuiPropertyPage (std::move (title)) {}
    ~DxuiWizardPage () override = default;

    void  SetNextEnabled (bool enabled);
    bool  IsNextEnabled  () const { return m_nextEnabled; }
    void  SetStep        (int step) { m_step = step; }
    int   GetStep        () const { return m_step; }

    //  The wizard installs this when the page is added, to follow
    //  SetNextEnabled.
    void  SetOnNextEnabledChanged (std::function<void ()> fn) { m_onNextEnabledChanged = std::move (fn); }

    virtual void  OnEnter     () {}
    virtual bool  OnNext      () { return true; }
    virtual void  OnBack      () {}
    virtual int   GetNextPage () const { return kNextInOrder; }

    //  False for a page that can't be left by Back, such as one after a
    //  step that can't be undone. Back is hidden there.
    virtual bool  HasBack     () const { return true; }


private:
    bool                    m_nextEnabled = true;
    int                     m_step        = 0;
    std::function<void ()>  m_onNextEnabledChanged;
};
