#include "Pch.h"

#include "CassoExplorer/Window/DriveTestPromptPresenter.h"
#include "CassoExplorer/Model/DriveTestPrompt.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "Core/TextEncoding.h"
#include "Seams/IMessageBoxes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestPromptPresenter::Show
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestPromptPresenter::Show (ExplorerContext & context, HWND hwnd, DriveTestPrompt & prompt, const std::wstring & title, const OpenFn & onOpen)
{
    DriveTestPrompt::Request  request;
    std::wstring              text;
    int                       answer = IDCANCEL;
    UINT                      icon   = MB_ICONWARNING;
    bool                      isOpen = false;



    if (m_isPrompting)
    {
        return;
    }

    m_isPrompting = true;

    while (prompt.TryTakeRequest (request))
    {
        if (!isOpen)
        {
            isOpen = true;

            if (onOpen)
            {
                onOpen (true);
            }
        }

        text = TextEncoding::NarrowToWide (request.text);

        if (request.kind == DriveTestPrompt::Kind::Confirm)
        {
            answer = context.messageBoxes.Show (hwnd, context.theme, text, title,
                                                MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2, { L"Erase and test", L"Cancel" }, 0);
            prompt.Answer (answer == IDOK);
            continue;
        }

        if (request.kind == DriveTestPrompt::Kind::Move)
        {
            answer = context.messageBoxes.Show (hwnd, context.theme, text, title,
                                                MB_OKCANCEL | MB_ICONINFORMATION, { L"Continue", L"Cancel" }, -1);
            prompt.Answer (answer == IDOK);
            continue;
        }

        if (request.kind == DriveTestPrompt::Kind::Swap)
        {
            answer = context.messageBoxes.Show (hwnd, context.theme, text, title,
                                                MB_OKCANCEL | MB_ICONINFORMATION, { L"Continue", L"Skip" }, -1);
            prompt.Answer (answer == IDOK);
            continue;
        }

        if (request.kind == DriveTestPrompt::Kind::SameDisk)
        {
            answer = context.messageBoxes.Show (hwnd, context.theme, text, title,
                                                MB_YESNOCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2, { L"Same disk", L"Different disk", L"Cancel" }, -1);

            prompt.AnswerSameDisk ((answer == IDYES) ? SameDiskAnswer::Same : (answer == IDNO) ? SameDiskAnswer::Different : SameDiskAnswer::Canceled);
            continue;
        }

        icon = (request.kind == DriveTestPrompt::Kind::Blocked) ? MB_ICONERROR : MB_ICONWARNING;
        context.messageBoxes.Show (hwnd, context.theme, text, title, MB_OK | icon, {}, -1);
    }

    if (isOpen && onOpen)
    {
        onOpen (false);
    }

    m_isPrompting = false;
}





