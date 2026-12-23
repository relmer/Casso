#pragma once

#include "Pch.h"

class ReplayProgressPanel;
class StateSaveProgress;





////////////////////////////////////////////////////////////////////////////////
//
//  StateSaveProgressDialog
//
//  The progress of a save of the machine's state that runs past
//  StateSaveProgress::kShowAfterMs. Hide, the Close button and Escape hide it,
//  and the save continues. It closes when the save ends.
//
////////////////////////////////////////////////////////////////////////////////

class StateSaveProgressDialog : public DxuiDialogWindow
{
public:
    static constexpr int   kWidthDip  = 420;
    static constexpr int   kHeightDip = 170;
    static constexpr UINT  kTickMs    = 100;

    static std::wstring  GetText (float fraction);

    //  Owned by `owner` and centered on it. With `isOwnerClosing`, it is
    //  centered where that window is and has no owner.
    static std::unique_ptr<StateSaveProgressDialog>  Open (HWND owner, bool isOwnerClosing, const IDxuiTheme * theme, const StateSaveProgress & progress);

protected:
    void  OnCreate     () override;
    void  OnDialogTick () override;

private:
    static RECT  GetCenteredRect (HWND window);

    void  Refresh ();

    const StateSaveProgress  * m_progress = nullptr;
    uint32_t                   m_saveId   = 0;
    ReplayProgressPanel      * m_panel    = nullptr;
};
