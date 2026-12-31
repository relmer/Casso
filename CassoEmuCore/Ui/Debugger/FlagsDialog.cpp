#include "Pch.h"

#include "Ui/Debugger/FlagsDialog.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FlagsDialogPanel::Init
//
////////////////////////////////////////////////////////////////////////////////

void FlagsDialogPanel::Init (std::span<DxuiCheckbox> boxes)
{
    m_boxes = boxes;

    for (DxuiCheckbox & box : m_boxes)
    {
        Adopt (box);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlagsDialogPanel::Layout
//
////////////////////////////////////////////////////////////////////////////////

void FlagsDialogPanel::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    int  row = scaler.ToPx (kRowDip);
    int  y   = boundsDip.top;



    SetBounds (boundsDip);

    for (DxuiCheckbox & box : m_boxes)
    {
        box.Layout (RECT { boundsDip.left, y, boundsDip.right, y + row }, scaler);
        y += row;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlagsDialog::GetFlags
//
////////////////////////////////////////////////////////////////////////////////

std::span<const FlagsDialog::Flag> FlagsDialog::GetFlags (DebugProcessor processor)
{
    static constexpr Flag  k6502Flags[] =
    {
        { L"N",   0x80, L"Negative"          },
        { L"V",   0x40, L"Overflow"          },
        { L"B",   0x10, L"Break"             },
        { L"D",   0x08, L"Decimal mode"      },
        { L"I",   0x04, L"Interrupt disable" },
        { L"Z",   0x02, L"Zero"              },
        { L"C",   0x01, L"Carry"             },
    };
    static constexpr Flag  kZ80Flags[] =
    {
        { L"S",   0x80, L"Sign"              },
        { L"Z",   0x40, L"Zero"              },
        { L"Y",   0x20, L"Undocumented"      },
        { L"H",   0x10, L"Half carry"        },
        { L"X",   0x08, L"Undocumented"      },
        { L"P/V", 0x04, L"Parity/overflow"   },
        { L"N",   0x02, L"Subtract"          },
        { L"C",   0x01, L"Carry"             },
    };



    return (processor == DebugProcessor::Z80) ? std::span<const Flag> (kZ80Flags) : std::span<const Flag> (k6502Flags);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlagsDialog::Describe
//
////////////////////////////////////////////////////////////////////////////////

std::wstring FlagsDialog::Describe (Byte p, DebugProcessor processor)
{
    std::wstring  text;



    for (const Flag & flag : GetFlags (processor))
    {
        if (!text.empty())
        {
            text += L"\n";
        }

        text += std::format (L"{}\t{}\t{}", flag.letter, flag.name, (p & flag.bit) ? 1 : 0);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlagsDialog::OnCreate
//
//  OK keeps its own click so the boxes are read before the dialog ends.
//
////////////////////////////////////////////////////////////////////////////////

void FlagsDialog::OnCreate()
{
    std::span<const Flag>    flags = GetFlags (m_processor);
    DxuiButton             * ok    = nullptr;



    for (size_t i = 0; i < flags.size(); i++)
    {
        const Flag & flag = flags[i];

        m_boxes[i].SetLabel   (std::format (L"{}  {}", flag.letter, flag.name));
        m_boxes[i].SetChecked ((m_p & flag.bit) != 0);
    }

    m_body = CreateDialogContent<FlagsDialogPanel>();
    m_body->Init (std::span (m_boxes).first (flags.size()));

    ok = AddDialogButton (L"OK", IDOK);
    AddDialogButton (L"Cancel", IDCANCEL);

    ok->SetOnClick ([this, flags]()
    {
        for (size_t i = 0; i < flags.size(); i++)
        {
            m_p = m_boxes[i].IsChecked() ? (Byte) (m_p | flags[i].bit) : (Byte) (m_p & ~flags[i].bit);
        }

        m_confirmed = true;
        EndDialog (IDOK);
    });

    SetInitialFocus (&m_boxes[0]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlagsDialog::Ask
//
////////////////////////////////////////////////////////////////////////////////

bool FlagsDialog::Ask (HWND owner, const IDxuiTheme * theme, Byte p, Byte & outP, DebugProcessor processor)
{
    static constexpr int      kHeightDip = 320;
    HRESULT                   hr         = S_OK;
    FlagsDialog               dialog;
    DxuiWindow::CreateParams  params;
    int                       extraDip   = (int) (GetFlags (processor).size() - GetFlags().size()) * FlagsDialogPanel::kRowDip;



    dialog.m_theme     = theme;
    dialog.m_p         = p;
    dialog.m_processor = processor;

    params.title                    = L"Flags";
    params.hInstance                = GetModuleHandleW (nullptr);
    params.ownerHwnd                = owner;
    params.initialSizeDip           = { 280, kHeightDip + extraDip };
    params.minSizeDip               = { 240, kHeightDip + extraDip };
    params.resizable                = false;
    params.insetContentBelowCaption = true;
    params.captionStyle             = DxuiCaptionStyle::CloseOnly;
    params.placement                = DxuiWindowPlacement::CenteredOnOwner;

    hr = dialog.Create (params);

    if (FAILED (hr))
    {
        return false;
    }

    dialog.SetTheme (theme);
    dialog.ShowModalDialog (IDOK);

    outP = dialog.m_p;
    return dialog.m_confirmed;
}
