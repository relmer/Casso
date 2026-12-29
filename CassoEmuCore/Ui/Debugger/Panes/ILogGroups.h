#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ILogGroups
//
//  A log whose list has one row for several entries that are one thing, such
//  as a tone's speaker toggles. The row opens to its entries, and the list
//  can have every entry on a row apart.
//
////////////////////////////////////////////////////////////////////////////////

class ILogGroups
{
public:
    virtual ~ILogGroups() = default;

    //  Opens or closes the row at a place in the list.
    virtual void  OpenGroup        (int viewRow, bool isOpen) = 0;

    virtual void  SetEveryRowShown (bool isShown) = 0;
    virtual bool  IsEveryRowShown  () const = 0;

    //  Whether any row can be one for several entries.
    virtual bool  HasGroups        () const = 0;

    //  The rows of the list again, after either of those.
    virtual void  Refresh          () = 0;

    //  Whether the text of a row already in the list changed since the last
    //  call.
    virtual bool  TakeGroupChange  () = 0;
};
