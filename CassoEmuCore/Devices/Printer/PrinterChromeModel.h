#pragma once

#include "Pch.h"

#include "Devices/Printer/PrinterStatusModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterCommandId
//
//  The printer window's toolbar commands. Print, Save and Copy deliver the
//  printout; the paper stays in the printer. Discard tears it off.
//
////////////////////////////////////////////////////////////////////////////////

enum class PrinterCommandId
{
    Print = 1,
    SaveAs,
    Copy,
    FormFeed,
    Discard
};





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterChromeModel
//
//  The text and enabled states of the printer window's toolbar and status bar
//  for a given printer state: which commands are enabled, the tip of each
//  command, the state text, and the page readout. Data in, data out, so a test
//  can run without a window.
//
//  A command that needs a printout is enabled once a row has printed. Form
//  feed is enabled once the guest print has been idle long enough, since
//  feeding mid-print would interleave a page break into the guest's stream.
//
////////////////////////////////////////////////////////////////////////////////

class PrinterChromeModel
{
public:
    static constexpr const wchar_t *  kpszHint =
        L"Scroll to review earlier pages. The view returns to a live print when idle.";

    static bool                 IsCommandEnabled (PrinterCommandId id, int rowsUsed, bool isPrinting);
    static std::wstring         GetCommandLabel  (PrinterCommandId id);

    // While the command is enabled the tip is the action. While it is disabled
    // the tip is the reason it is unavailable.
    static const wchar_t *      GetCommandTip    (PrinterCommandId id, bool isEnabled);

    static const wchar_t *      GetStatusText    (PrinterStatus status);

    // The page the print head is on, counting from 1. A blank sheet is page 1.
    static int                  GetPageNumber    (int rowsUsed);
    static std::wstring         GetPageText      (int rowsUsed);
};
