#include "Pch.h"

#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/Picker/PickerRequest.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "CassoExplorer/Window/IExplorerWindow.h"
#include "CassoExplorer/Window/Managers/ExplorerInput.h"
#include "CassoExplorer/Window/Managers/ExplorerPickerMode.h"
#include "CassoExplorer/Window/Panes/ExplorerAddressBar.h"
#include "CassoExplorer/Window/Panes/ExplorerListPane.h"
#include "CassoExplorer/Window/Panes/ExplorerPickerBar.h"
#include "CassoExplorer/Window/Panes/ExplorerPickerSearch.h"
#include "Core/UnicodeSymbols.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerSearch::ExplorerPickerSearch
//
////////////////////////////////////////////////////////////////////////////////

ExplorerPickerSearch::ExplorerPickerSearch (ExplorerContext & context)
    : m_context (context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerSearch::Create
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerPickerSearch::Create()
{
    //  A save form has the window's usual search box beside the address
    //  bar instead.
    if (!m_context.IsPicker() || m_context.app.picker->IsSave())
    {
        return;
    }

    m_box = m_context.window.CreateChild<DxuiTextInput>();

    m_context.window.SetMouseHandler (m_box, [this] (const DxuiMouseEvent & ev) { return HandleMouse (ev); });

    //  A path pasted here can be as long as any path.
    m_box->SetMaxLength   (MAX_PATH);
    m_box->SetPlaceholder (L"Search by name");
    m_box->SetOnChange    ([this] (const std::wstring & text) { HandleChange (text); });

    if (!m_context.app.picker->initialSearch.empty())
    {
        m_box->SetText (m_context.app.picker->initialSearch);
        m_context.browser.SetNameFilter (m_context.app.picker->initialSearch);
        m_lastText = m_context.app.picker->initialSearch;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerSearch::Layout
//
////////////////////////////////////////////////////////////////////////////////

RECT ExplorerPickerSearch::Layout (const RECT & rect)
{
    const DxuiDpiScaler &  scaler = m_context.scaler;
    RECT                   below  = rect;
    int                    band   = scaler.ToPx (kBandDip);
    int                    height = scaler.ToPx (kBoxDip);
    int                    pad    = scaler.ToPx (kEdgePadDip);
    int                    top    = 0;



    if (m_box == nullptr)
    {
        return rect;
    }

    if (!m_isConfigured && m_context.window.GetHwnd() != nullptr)
    {
        m_box->SetTextRenderer   (m_context.window.GetTextRenderer());
        m_box->SetHwnd           (m_context.window.GetHwnd());
        m_box->SetFont           (DxuiAddressBar::kVariableTextFace, DxuiAddressBar::kFontDip);
        m_box->SetExplorerChrome (true);
        m_box->SetTrailingGlyph  (s_kpszMdl2Search, DxuiTextRenderer::IsFontFamilyInstalled (DxuiToolbar::kFluentIconFace) ? DxuiToolbar::kFluentIconFace : DxuiToolbar::kMdl2IconFace);
        m_box->SetClearGlyph     (s_kpszMdl2Cancel);

        m_isConfigured = true;
    }

    band        = (std::min) (band, (int) (rect.bottom - rect.top));
    top         = rect.top + (band - height) / 2;
    below.top   = rect.top + band;

    m_box->Layout (RECT { rect.left + pad, top, (std::max) (rect.left + pad, (LONG) (rect.right - pad)), top + height }, scaler);

    return below;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerSearch::Focus
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerPickerSearch::Focus()
{
    if (m_box == nullptr)
    {
        return;
    }

    m_context.input.SetFocusPane (ExplorerPane::PickerSearch);
    m_box->SetSelection (0, m_box->GetText().size());
    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerSearch::Clear
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerPickerSearch::Clear()
{
    if (m_box == nullptr || m_box->GetText().empty())
    {
        return;
    }

    m_box->SetText (L"");
    m_lastText.clear();
    m_context.browser.SetNameFilter (L"");
    m_context.pickerBar.Update();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerSearch::IsRootedPath
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerPickerSearch::IsRootedPath (const std::wstring & text)
{
    std::wstring  path    = text.starts_with (L'"') ? text.substr (1) : text;
    bool          isDrive = path.size() >= 3 && iswalpha (path[0]) && path[1] == L':' && path[2] == L'\\';
    bool          isUnc   = path.starts_with (L"\\\\");



    return isDrive || isUnc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerSearch::GetText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ExplorerPickerSearch::GetText() const
{
    return (m_box != nullptr) ? m_box->GetText() : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerSearch::HandleMouse
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerPickerSearch::HandleMouse (const DxuiMouseEvent & ev)
{
    if (m_box == nullptr)
    {
        return false;
    }

    if (ev.kind == DxuiMouseEventKind::Down)
    {
        m_context.input.SetFocusPane (ExplorerPane::PickerSearch);
    }

    m_box->OnMouse (ev);
    m_context.window.Invalidate();

    return ev.kind != DxuiMouseEventKind::Leave && !ev.IsRightRelease();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerSearch::HandleKey
//
//  Down moves to the list's first row. Enter inserts the only match, or
//  moves to the list when there are several. Escape empties the box, and
//  closes the picker when it is empty.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerPickerSearch::HandleKey (const DxuiKeyEvent & ev)
{
    bool  isDown = ev.kind == DxuiKeyEventKind::Down && !ev.ctrl && !ev.alt;



    if (m_box == nullptr)
    {
        return false;
    }

    if (isDown && ev.vk == VK_DOWN)
    {
        MoveToList();
        return true;
    }

    if (isDown && ev.vk == VK_RETURN)
    {
        if (IsRootedPath (m_box->GetText()))
        {
            m_context.addressBar.SubmitAddress (m_box->GetText());
        }
        else if (m_context.browser.GetRows().size() == 1)
        {
            m_context.listPane.SetListSelection ({ 0 });
            m_context.pickerMode.Confirm();
        }
        else
        {
            MoveToList();
        }

        return true;
    }

    if (isDown && ev.vk == VK_ESCAPE && !m_box->GetText().empty())
    {
        m_box->SetText (L"");
        m_lastText.clear();
        ApplyFilter (L"");
        return true;
    }

    return m_box->OnKey (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerSearch::HandleFocusChanged
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerPickerSearch::HandleFocusChanged (bool isFocused)
{
    if (m_box != nullptr)
    {
        m_box->SetFocused (isFocused);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerSearch::IsCaretOn
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerPickerSearch::IsCaretOn() const
{
    return m_box != nullptr && m_box->IsCaretOn();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerSearch::HandleChange
//
//  A paste is a change that adds more than one character at once. A pasted
//  path goes to that path, as the address bar does. A path typed a key at a
//  time goes there on Enter, so a folder partway along isn't opened.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerPickerSearch::HandleChange (const std::wstring & text)
{
    bool  isPaste = text.size() > m_lastText.size() + 1;



    m_lastText = text;

    if (isPaste && IsRootedPath (text))
    {
        m_context.addressBar.SubmitAddress (text);
        return;
    }

    ApplyFilter (text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerSearch::ApplyFilter
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerPickerSearch::ApplyFilter (const std::wstring & text)
{
    m_context.browser.SetNameFilter (text);
    m_context.listPane.FillList();
    m_context.pickerBar.Update();
    m_context.window.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerSearch::MoveToList
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerPickerSearch::MoveToList()
{
    if (m_context.browser.GetRows().empty())
    {
        return;
    }

    m_context.input.SetFocusPane (ExplorerPane::List);

    if (!m_context.listPane.HasSelection())
    {
        m_context.listPane.SetListSelection ({ 0 });
    }
}
