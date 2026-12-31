#pragma once

#include "Pch.h"

#include "CassoExplorer/Window/DiskChoiceForm.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoicePanel
//
//  The controls that pick a disk, and a note under them.
//
////////////////////////////////////////////////////////////////////////////////

class DiskChoicePanel : public DxuiPanel, public IDxuiMeasuredContent
{
public:
    void  Init   (DiskChoiceForm & form, DxuiLabel & note, bool hasNote);
    void  Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;

    bool  TryMeasureHeightPx (IDxuiTextRenderer & text, const IDxuiTheme & theme, int widthPx, int & heightPx) override;

private:
    static constexpr int  kNoteGapDip  = 14;
    static constexpr int  kNoteDip     = 54;
    static constexpr int  kMostRowsDip = 3 * DiskChoiceForm::kRowDip + 2 * DiskChoiceForm::kGapDip;

    DiskChoiceForm  * m_form = nullptr;   // non-owning
    DxuiLabel       * m_note = nullptr;   // non-owning
    DxuiDpiScaler     m_scaler;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceDialog
//
//  Picks the disk of the runs selected in the tree: a new disk with a name, or
//  one in the catalog, and the side. OK is disabled until a new disk has a name.
//
////////////////////////////////////////////////////////////////////////////////

class DiskChoiceDialog : public DxuiDialogWindow
{
public:
    //  The note for the disk that is picked.
    using NoteFn = std::function<std::wstring (const DiskChoice & choice)>;

    void  Configure (const IDxuiTheme * theme, const DiagnosticCatalogData & catalog, NoteFn getNote, const std::string & diskId, const std::wstring & newName);

    bool                IsConfirmed () const { return m_isConfirmed; }
    const DiskChoice  & GetChoice   () const { return m_choice; }

    //  Runs the dialog over `owner`, with the disk `diskId` picked at first, or
    //  a new disk with `newName` in its name's field.
    //  False when it was canceled or could not open.
    static bool  Ask (HWND owner, const IDxuiTheme * theme, const DiagnosticCatalogData & catalog, NoteFn getNote, const std::string & diskId, const std::wstring & newName, DiskChoice & outChoice);

protected:
    void  OnCreate() override;

private:
    void  Update ();
    void  Accept ();

    const IDxuiTheme             * m_theme       = nullptr;   // non-owning
    const DiagnosticCatalogData  * m_catalog     = nullptr;   // non-owning
    NoteFn                         m_getNote;
    std::string                    m_diskId;
    std::wstring                   m_newName;
    DiskChoice                     m_choice;
    bool                           m_isConfirmed = false;
    DiskChoiceForm                 m_form;
    DxuiLabel                      m_note;
    DiskChoicePanel              * m_body        = nullptr;   // non-owning
    DxuiButton                   * m_ok          = nullptr;   // non-owning
};
