#pragma once

#include "Pch.h"

#include "Ui/DiskInspector/Blocks/BlockInspectorInterfaces.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FakeBlockFrame
//
//  IBlockFrame that counts closes and captions, and has the last caption.
//
////////////////////////////////////////////////////////////////////////////////

class FakeBlockFrame : public IBlockFrame
{
public:
    int             closes        = 0;
    int             closeRequests = 0;
    int             captions      = 0;
    std::wstring    caption;
    vector<size_t>  marks;
    double          zoom          = 1.0;

    void    CloseWindow  () override                                                         { closes++; }
    void    RequestClose () override                                                         { closeRequests++; }
    void    MarkDirty    () override                                                         {}
    void    SetCaption   (const std::wstring & title, const vector<size_t> & newMarks) override { captions++; caption = title; marks = newMarks; }
    double  GetZoom      () const override                                                   { return zoom; }
    void    SetZoom      (double value) override                                             { zoom = value; }
};
