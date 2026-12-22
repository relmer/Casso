#include "Pch.h"

#include "PrinterChromeModel.h"

#include "Devices/Printer/PrinterTypes.h"





static constexpr wchar_t  s_kpszPrintTip      [] = L"Send the printout to a Windows printer (the paper stays in the printer, so you can also save or copy it)";
static constexpr wchar_t  s_kpszPrintOffTip   [] = L"Print (nothing has been printed yet)";
static constexpr wchar_t  s_kpszSaveTip       [] = L"Save the printout as a PNG image file (the paper stays in the printer)";
static constexpr wchar_t  s_kpszSaveOffTip    [] = L"Save (nothing has been printed yet)";
static constexpr wchar_t  s_kpszCopyTip       [] = L"Copy the whole printout to the clipboard (the paper stays in the printer)";
static constexpr wchar_t  s_kpszCopyOffTip    [] = L"Copy to clipboard (nothing has been printed yet)";
static constexpr wchar_t  s_kpszFeedTip       [] = L"Feed the paper to the top of the next page";
static constexpr wchar_t  s_kpszFeedOffTip    [] = L"Form feed (waiting for the current print to finish)";
static constexpr wchar_t  s_kpszDiscardTip    [] = L"Tear off the printout and throw it away, loading a fresh sheet";
static constexpr wchar_t  s_kpszDiscardOffTip [] = L"Discard (nothing has been printed yet)";

static constexpr wchar_t  s_kpszIdle          [] = L"Idle";
static constexpr wchar_t  s_kpszReceiving     [] = L"Receiving";
static constexpr wchar_t  s_kpszPending       [] = L"Output pending";
static constexpr wchar_t  s_kpszError         [] = L"Error";





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterChromeModel::IsCommandEnabled
//
////////////////////////////////////////////////////////////////////////////////

bool PrinterChromeModel::IsCommandEnabled (PrinterCommandId id, int rowsUsed, bool isPrinting)
{
    bool  hasContent = rowsUsed > 0;
    bool  isEnabled  = hasContent;



    if (id == PrinterCommandId::FormFeed)
    {
        isEnabled = !isPrinting;
    }

    return isEnabled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterChromeModel::GetCommandLabel
//
//  Print and Save have an ellipsis because a dialog follows. Copy does not,
//  because it completes immediately.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring PrinterChromeModel::GetCommandLabel (PrinterCommandId id)
{
    std::wstring  label;



    switch (id)
    {
        case PrinterCommandId::Print:    label = std::wstring (L"Print") + s_kchEllipsis; break;
        case PrinterCommandId::SaveAs:   label = std::wstring (L"Save")  + s_kchEllipsis; break;
        case PrinterCommandId::Copy:     label = L"Copy";                                 break;
        case PrinterCommandId::FormFeed: label = L"Form feed";                            break;
        case PrinterCommandId::Discard:  label = L"Discard";                              break;
    }

    return label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterChromeModel::GetCommandTip
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * PrinterChromeModel::GetCommandTip (PrinterCommandId id, bool isEnabled)
{
    const wchar_t *  tip = L"";



    switch (id)
    {
        case PrinterCommandId::Print:    tip = isEnabled ? s_kpszPrintTip   : s_kpszPrintOffTip;   break;
        case PrinterCommandId::SaveAs:   tip = isEnabled ? s_kpszSaveTip    : s_kpszSaveOffTip;    break;
        case PrinterCommandId::Copy:     tip = isEnabled ? s_kpszCopyTip    : s_kpszCopyOffTip;    break;
        case PrinterCommandId::FormFeed: tip = isEnabled ? s_kpszFeedTip    : s_kpszFeedOffTip;    break;
        case PrinterCommandId::Discard:  tip = isEnabled ? s_kpszDiscardTip : s_kpszDiscardOffTip; break;
    }

    return tip;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterChromeModel::GetStatusText
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * PrinterChromeModel::GetStatusText (PrinterStatus status)
{
    const wchar_t *  text = s_kpszIdle;



    switch (status)
    {
        case PrinterStatus::Idle:      text = s_kpszIdle;      break;
        case PrinterStatus::Receiving: text = s_kpszReceiving; break;
        case PrinterStatus::Pending:   text = s_kpszPending;   break;
        case PrinterStatus::Error:     text = s_kpszError;     break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterChromeModel::GetPageNumber
//
//  A row on the first page is rows 0 through kPageRows - 1, so the page is
//  the last printed row divided by the rows in a page, plus one.
//
////////////////////////////////////////////////////////////////////////////////

int PrinterChromeModel::GetPageNumber (int rowsUsed)
{
    int  lastRow = (std::max) (rowsUsed - 1, 0);



    return lastRow / PrinterGrid::kPageRows + 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterChromeModel::GetPageText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring PrinterChromeModel::GetPageText (int rowsUsed)
{
    return std::format (L"Page {}", GetPageNumber (rowsUsed));
}
