#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IContentDetails
//
//  The lines in File Explorer's Content view for a file or folder beside its
//  name, read in the background, with a message posted to the window when
//  any arrive.
//
//  A SEAM BECAUSE A TEST MAY NOT CALL THE SHELL. Reading the values opens the
//  file through its property handler.
//
////////////////////////////////////////////////////////////////////////////////

class IContentDetails
{
public:
    //  One place in the Content row, after the name: under it, then the
    //  middle column's two lines, then the right column's two. A place with
    //  an empty value is drawn blank.
    struct Slot
    {
        std::wstring  label;
        std::wstring  value;
    };

    static constexpr size_t  kSlotCount = 5;

    using Slots = std::array<Slot, kSlotCount>;

    virtual ~IContentDetails () = default;

    //  Starts reading; `message` goes to `hwnd` when details arrive.
    virtual void  Start (HWND hwnd, UINT message) = 0;

    //  The details for a path when they have been read; otherwise queues the
    //  path and returns false.
    virtual bool  TryGet (const std::wstring & path, Slots & outSlots) = 0;

    //  Whether details arrived since the last call.
    virtual bool  TakeArrived () = 0;

    //  Clears every item's details, as a folder's change may have changed
    //  them.
    virtual void  Clear () = 0;
};
