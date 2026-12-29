#pragma once

#include "Pch.h"

class DriveTestPrompt;
struct ExplorerContext;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPromptPresenter
//
//  A disk check's messages and confirmation, displayed by the drive test
//  window's pages, so each is modal and topmost within the app and is used
//  from the keyboard with Tab, the arrow keys, Enter, Space, and Escape. The
//  confirmation's default button is Cancel, and only Erase and test confirms;
//  Cancel, Escape, and closing it are no, and the run then sends Cancel,
//  which turns the Apple's motor off. A Show while a message is open
//  returns at once, and requests queued then open after the open message
//  closes.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestPromptPresenter
{
public:
    //  `onOpen` is called with true before the first message opens, and with
    //  false after the last one closes, so a test's clock can stop meanwhile.
    using OpenFn = std::function<void (bool isOpen)>;

    void  Show (ExplorerContext & context, HWND hwnd, DriveTestPrompt & prompt, const std::wstring & title, const OpenFn & onOpen = {});

private:
    bool  m_isPrompting = false;
};
