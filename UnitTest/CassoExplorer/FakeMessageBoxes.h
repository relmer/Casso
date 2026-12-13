#pragma once

#include "Pch.h"

#include "Seams/IMessageBoxes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FakeMessageBoxes
//
//  Message boxes that return `answer` at once and put nothing on screen.
//  `captions` lists the caption of each box.
//
////////////////////////////////////////////////////////////////////////////////

class FakeMessageBoxes : public IMessageBoxes
{
public:

    int                        answer = IDCANCEL;
    std::vector<std::wstring>  captions;


    int  Show (HWND, const IDxuiTheme *, const std::wstring &, const std::wstring & caption, UINT, const std::vector<const wchar_t *> &, int) override
    {
        captions.push_back (caption);
        return answer;
    }
};
