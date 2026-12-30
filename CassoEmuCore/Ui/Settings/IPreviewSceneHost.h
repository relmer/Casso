#pragma once

#include "Pch.h"

class EmulatorShell;
class ThemePage;





////////////////////////////////////////////////////////////////////////////////
//
//  IPreviewSceneHost
//
//  What SettingsPreviewScene draws the theme preview from and into.
//  SettingsSheet implements it.
//
////////////////////////////////////////////////////////////////////////////////

class IPreviewSceneHost
{
public:
    virtual ~IPreviewSceneHost() = default;

    // Null before the window's pages exist.
    virtual ThemePage     *  GetPreviewPage  () const = 0;
    virtual EmulatorShell *  GetPreviewShell () const = 0;

    // The window whose device the scene is drawn with.
    virtual DxuiHwndSource *  GetPreviewSource () const = 0;

    // The part of the window a scrolled page is visible in, or nothing when
    // the page fits.
    virtual std::optional<RECT>  GetPreviewViewportPx () const = 0;
};
