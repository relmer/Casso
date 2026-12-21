#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSavedInfobar
//
//  The infobar across the top of the debugger window after a trace is saved.
//  It has the file's name, an Open button, a "Show in folder" button and a
//  close button. Open and "Show in folder" close the infobar.
//
//  The text and the buttons are separate controls in the window's tree, so the
//  buttons are in the window's tab order while the infobar is up and out of it
//  otherwise. The window passes the mouse to RouteMouse, which passes it to the
//  button under the pointer.
//
////////////////////////////////////////////////////////////////////////////////

class TraceSavedInfobar
{
public:
    using ChangedFn = std::function<void()>;
    using FileFn    = std::function<void (const std::wstring & path)>;

    TraceSavedInfobar (DxuiPanel & parent, ChangedFn onChanged, FileFn onOpen, FileFn onShowInFolder);

    //  The infobar's text for a saved file.
    static std::wstring  GetText (const std::wstring & path);

    void           Show             (const std::wstring & path);
    void           Hide             ();
    int            Place            (const RECT & area, const DxuiDpiScaler & scaler);
    bool           IsShown          () const;
    bool           OwnsControl      (const IDxuiControl * control) const;
    bool           RouteMouse       (const DxuiMouseEvent & ev);

    //  The button under a point while the infobar is up; null for none.
    DxuiButton   * GetButtonAt      (POINT atDip) const;
    DxuiInfoBar  * GetBar           () const { return m_bar; }
    DxuiButton   * GetOpenButton    () const { return m_openButton; }
    DxuiButton   * GetFolderButton  () const { return m_folderButton; }
    DxuiButton   * GetCloseButton   () const { return m_closeButton; }

private:
    static constexpr float  kButtonHeightDip = 26.0f;
    static constexpr float  kOpenWidthDip    = 80.0f;
    static constexpr float  kFolderWidthDip  = 124.0f;
    static constexpr float  kCloseWidthDip   = 26.0f;
    static constexpr float  kGapDip          = 8.0f;
    static constexpr float  kEdgeDip         = 10.0f;
    static constexpr float  kBandPadDip      = 4.0f;

    void  OnFileClicked  (const FileFn & action);

    DxuiInfoBar  * m_bar          = nullptr;
    DxuiButton   * m_openButton   = nullptr;
    DxuiButton   * m_folderButton = nullptr;
    DxuiButton   * m_closeButton  = nullptr;
    std::wstring   m_path;
    ChangedFn      m_onChanged;
    FileFn         m_onOpen;
    FileFn         m_onShowInFolder;
};
