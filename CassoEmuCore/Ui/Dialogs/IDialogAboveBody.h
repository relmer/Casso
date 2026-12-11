#pragma once

#include "Pch.h"

class DxuiWindow;





////////////////////////////////////////////////////////////////////////////////
//
//  IDialogAboveBody
//
//  A control above a DialogDefinition's body, for content beyond text runs
//  and pictures. It is laid out across the body's width at GetHeightDip, is
//  passed the dialog's mouse events and ticks, and is attached to the
//  dialog's window while the window exists, for popups and text measurement.
//
////////////////////////////////////////////////////////////////////////////////

class IDialogAboveBody : public IDxuiControl
{
public:
    virtual int   GetHeightDip     () const              = 0;
    virtual int   GetWidthDip      () const              { return 0; }   // the dialog's minimum width for it, or 0 for none
    virtual void  AttachToWindow   (DxuiWindow & window) = 0;
    virtual void  DetachFromWindow ()                    = 0;
};
