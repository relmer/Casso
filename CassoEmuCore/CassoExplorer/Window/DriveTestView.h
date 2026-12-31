#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveTestPageModel.h"
#include "CassoExplorer/Window/DriveTestAreaPane.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestView
//
//  The settings and the results of one drive test, on the test's page. The page
//  makes the controls through the pane, and sets them from the model with Apply
//  whenever the model changes. A setting's change goes to the model, then
//  onChanged is called.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestView
{
public:
    struct Source
    {
        std::function<DriveTestPageModel & ()>  getModel;
        std::function<void()>                   onChanged;
        std::function<void()>                   onSaveCapture;
        std::function<void()>                   onFindCause;
    };

    DriveTestView (DriveTestAreaPane & pane, const Source & source) : m_pane (pane), m_source (source) {}
    virtual ~DriveTestView() = default;

    //  The view for a test. A quarter-track scan has none.
    static std::unique_ptr<DriveTestView>  Make (DriveTestKind kind, DriveTestAreaPane & pane, const Source & source);

    virtual bool  IsErasing () const { return false; }
    virtual bool  CanStart  (const DriveTestPageModel & model) const { return model.CanStart(); }

    virtual void  CreateSettings () {}
    virtual int   PlaceSettings  (int left, int right, int top) { (void) left; (void) right; return top; }
    virtual void  CreateResults  () {}
    virtual void  PlaceResults   (int left, int right, int top) { (void) left; (void) right; (void) top; }

    //  Returns whether the controls must be placed again.
    virtual bool  Apply (const DriveTestPageModel & model) = 0;

protected:
    //  Sets a label's text, and returns whether it changed.
    static bool  SetText (DxuiLabel & label, const std::wstring & text);

    //  Sets the picked segment, and enables the others only when the setting
    //  can change.
    static void  SetPick (DxuiSegmentedControl & picker, int selected, bool canChange);

    DriveTestAreaPane  & m_pane;
    Source               m_source;
};
