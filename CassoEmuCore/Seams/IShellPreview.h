#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IShellPreview
//
//  Windows' preview of a host file, as File Explorer's Preview pane draws
//  it: the file type's preview handler in a window over the pane, or, for a
//  picture or a video, the shell's large thumbnail. Each load has a number,
//  and a result for any load but the latest is dropped.
//
//  A SEAM BECAUSE A TEST MAY NOT CALL THE SHELL OR CREATE A WINDOW. A handler
//  runs in a helper process whose window is placed over the pane.
//
////////////////////////////////////////////////////////////////////////////////

class IShellPreview
{
public:
    enum class Outcome { Shown, Picture, Failed };

    struct Result
    {
        uint64_t               request = 0;
        Outcome                outcome = Outcome::Failed;
        std::vector<uint32_t>  bgra;
        int                    width   = 0;
        int                    height  = 0;
    };

    virtual ~IShellPreview () = default;

    //  Starts the previews over `owner`. Each finished load posts `message`
    //  to `owner`; the owner calls OnHelperMessage with the helpers'
    //  messages.
    virtual HRESULT  Start (HWND owner, UINT message) = 0;

    //  Loads a preview at `rectPx` in the owner's client area, unloading the
    //  one before; returns the load's number.
    virtual uint64_t  Load    (const std::wstring & path, const RECT & rectPx, COLORREF background, COLORREF text) = 0;
    virtual void      SetRect (const RECT & rectPx) = 0;

    //  Makes the preview visible over the pane, once a handler draws in it.
    virtual void  ShowHost (bool show) = 0;
    virtual void  Unload   () = 0;

    //  A helper's message to the owner; returns whether it was one.
    virtual bool  OnHelperMessage (UINT msg, WPARAM wParam, LPARAM lParam) = 0;

    //  The latest load's result, once; false when none has arrived.
    virtual bool  TakeResult (Result & outResult) = 0;
};
