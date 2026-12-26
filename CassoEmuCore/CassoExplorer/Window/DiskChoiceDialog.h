#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DiskAssignment.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoicePanel
//
//  The two kinds of disk as one group of radio buttons, with the name's field under
//  the first and the list under the second, then the side and a note.
//
////////////////////////////////////////////////////////////////////////////////

class DiskChoicePanel : public DxuiPanel, public IDxuiMeasuredContent
{
public:
    using KindFn = std::function<void (int kind)>;

    struct Parts
    {
        DxuiRadioGroup  * kinds     = nullptr;
        DxuiLabel       * nameLabel = nullptr;
        DxuiLabel       * required  = nullptr;
        DxuiTextInput   * name      = nullptr;
        DxuiListView    * list      = nullptr;
        DxuiLabel       * sideLabel = nullptr;
        DxuiRadioGroup  * sides     = nullptr;
        DxuiLabel       * note      = nullptr;
    };

    //  `onPress` is called with the kind whose field or list is pressed.
    void  Init    (const Parts & parts, bool hasList, KindFn onPress);
    void  Layout  (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    bool  OnMouse (const DxuiMouseEvent & ev) override;

    bool  TryMeasureHeightPx (IDxuiTextRenderer & text, const IDxuiTheme & theme, int widthPx, int & heightPx) override;

private:
    static constexpr int  kRowDip     = 28;
    static constexpr int  kGapDip     = 8;
    static constexpr int  kSectionDip = 14;
    static constexpr int  kIndentDip  = 22;
    static constexpr int  kLabelDip   = 44;
    static constexpr int  kStarDip    = 14;
    static constexpr int  kListDip    = 132;
    static constexpr int  kSideDip    = 56;
    static constexpr int  kNoteDip    = 36;

    Parts          m_parts;
    KindFn         m_onPress;
    DxuiDpiScaler  m_scaler;
    bool           m_hasList = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceDialog
//
//  Picks the disk of a run: a new disk with a name, or one in the list, and the
//  side. OK is disabled until there is a name or a disk in the list is
//  selected.
//
////////////////////////////////////////////////////////////////////////////////

class DiskChoiceDialog : public DxuiDialogWindow
{
public:
    static constexpr size_t  kMaxNameLength = 64;
    static constexpr int     kNew           = 0;
    static constexpr int     kListed        = 1;

    void  Configure (const IDxuiTheme * theme, const DiagnosticCatalogData & catalog, const std::wstring & note);

    bool                IsConfirmed () const { return m_isConfirmed; }
    const DiskChoice  & GetChoice   () const { return m_choice; }

    //  Runs the dialog over `owner`. False when it was
    //  canceled or could not open.
    static bool  Ask (HWND owner, const IDxuiTheme * theme, const DiagnosticCatalogData & catalog, const std::wstring & note, DiskChoice & outChoice);

protected:
    void  OnCreate() override;

private:
    void  SetKind   (int kind);
    void  Update    ();
    void  Accept    ();
    bool  CanAccept () const;

    const IDxuiTheme                                  * m_theme       = nullptr;   // non-owning
    std::vector<std::pair<std::string, std::wstring>>   m_disks;
    std::wstring                                        m_noteText;
    DiskChoice                                          m_choice;
    bool                                                m_isConfirmed = false;
    DxuiRadioGroup                                      m_kinds;
    DxuiLabel                                           m_nameLabel;
    DxuiLabel                                           m_required;
    DxuiTextInput                                       m_name;
    DxuiListView                                        m_list;
    DxuiLabel                                           m_sideLabel;
    DxuiRadioGroup                                      m_sides;
    DxuiLabel                                           m_note;
    DiskChoicePanel                                   * m_body        = nullptr;   // non-owning
    DxuiButton                                        * m_ok          = nullptr;   // non-owning
};
