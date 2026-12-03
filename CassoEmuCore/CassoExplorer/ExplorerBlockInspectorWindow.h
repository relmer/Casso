#pragma once

#include "Pch.h"

#include "CassoExplorer/InspectorWindowSet.h"

class BlockInspectorWindow;
class IBlockMapCache;
class IDiskFileIo;
class IHostDialogs;





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerBlockInspectorWindow
//
//  A BlockInspectorWindow as InspectorWindowSet drives it, for an image file
//  of blocks: opened over the Explorer window with that window's icon. It
//  has no walkthrough. Its saved state is the placement the inspector
//  windows share, and where the block fields go.
//
////////////////////////////////////////////////////////////////////////////////

class ExplorerBlockInspectorWindow : public InspectorWindowSet::Window
{
public:
    ExplorerBlockInspectorWindow  (const std::wstring & path, IDiskFileIo & fileIo, const std::wstring & displayName = {}, IBlockMapCache * maps = nullptr, IHostDialogs * dialogs = nullptr);
    ~ExplorerBlockInspectorWindow () override;

    HRESULT  Create          (HINSTANCE hInstance, HWND anchor, const DxuiTheme * theme, IDiskInspectorHost * host) override;
    void     Front           () override;
    void     ApplyPrefs      (const DiskInspectorPrefs & prefs, bool isPositioned) override;
    void     GetPrefs        (DiskInspectorPrefs & inOut) const override;
    void     OpenWalkthrough () override {}
    HRESULT  ShowDisk        () override { return S_OK; }
    HRESULT  RenderFrame     () override;
    void     ReloadDisk      () override;
    void     NoteFileGone    () override;
    void     CompareWith     (const std::wstring & pathB) override;
    void     ChangeTheme     (const DxuiTheme * theme) override;
    HWND     GetHwnd         () const override;
    bool     ConfirmExit     () override;
    void     Close           () override;
    void     Maximize        () override;

private:
    std::wstring                           m_path;
    IDiskFileIo                          & m_fileIo;
    std::unique_ptr<BlockInspectorWindow>  m_window;
};
