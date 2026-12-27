#pragma once

#include "Pch.h"

class DxuiWindow;
struct DialogTextRun;





////////////////////////////////////////////////////////////////////////////////
//
//  IDialogBodyExtra
//
//  A control in a DialogDefinition's body, for content beyond text runs and
//  pictures: above the body's text or below it, by GetPlacement. It is laid
//  out across the body's width at GetHeightDip, is passed the dialog's mouse
//  events and ticks, and is attached to the dialog's window while the window
//  exists, for popups and text measurement. A control the body's text depends
//  on changes the text through the updater the dialog passes it.
//
////////////////////////////////////////////////////////////////////////////////

enum class DialogExtraPlacement
{
    Above,
    Below,
};

class IDialogBodyExtra : public IDxuiControl
{
public:
    using TextUpdateFn = std::function<void (const std::vector<DialogTextRun> & runs)>;

    virtual DialogExtraPlacement  GetPlacement () const { return DialogExtraPlacement::Above; }

    virtual int   GetHeightDip     () const              = 0;
    virtual int   GetWidthDip      () const              { return 0; }   // the dialog's minimum width for it, or 0 for none
    virtual void  AttachToWindow   (DxuiWindow & window) = 0;
    virtual void  DetachFromWindow ()                    = 0;
    virtual void  SetTextUpdater   (TextUpdateFn)        {}
};
