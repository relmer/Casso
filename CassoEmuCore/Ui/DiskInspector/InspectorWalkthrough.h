#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WalkthroughArea
//
//  The part of the window a walkthrough step is about, None for the steps
//  on disk facts.
//
////////////////////////////////////////////////////////////////////////////////

enum class WalkthroughArea
{
    Platter,
    Toolbar,
    Track,
    Tabs,
    Strip,
    None,
};






////////////////////////////////////////////////////////////////////////////////
//
//  InspectorWalkthrough
//
//  The inspector's walkthrough (FR-153): a step for each area of the window,
//  then steps on basic disk facts, for a DxuiWalkthrough.
//
////////////////////////////////////////////////////////////////////////////////

class InspectorWalkthrough
{
public:
    struct Step
    {
        WalkthroughArea  area     = WalkthroughArea::None;
        LPCWSTR          title    = L"";
        LPCWSTR          body     = L"";

        //  The text for a window on an image file, which has no drives,
        //  where it differs from `body` (FR-001).
        LPCWSTR          fileBody = nullptr;
    };

    static std::span<const Step>  GetSteps ();

    //  The steps for a window with drives, or on an image file.
    static std::vector<DxuiWalkthroughStep>  BuildSteps (bool hasDrives);
};
