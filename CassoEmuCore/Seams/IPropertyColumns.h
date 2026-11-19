#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/CatalogModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IPropertyColumns
//
//  The shell properties File Explorer offers as list columns from Choose
//  Details, and each item's values of the ones chosen, read in the
//  background, with a message posted to the window when any arrive.
//
//  A SEAM BECAUSE A TEST MAY NOT CALL THE SHELL. Reading the values opens the
//  file through its property handler.
//
////////////////////////////////////////////////////////////////////////////////

class IPropertyColumns
{
public:
    struct Property
    {
        std::wstring  canonicalName;
        std::wstring  title;
        int           widthDip     = 0;
        bool          rightAligned = false;
    };

    //  One value an item has for each chosen property, in their order.
    using Values = std::vector<CatalogModel::PropertyKey>;

    virtual ~IPropertyColumns () = default;

    //  Starts reading; `message` goes to `hwnd` when values arrive.
    virtual void  Start (HWND hwnd, UINT message) = 0;

    //  The properties read for each item, by canonical name. A change clears
    //  the values read for the last ones.
    virtual void  SetProperties (const std::vector<std::wstring> & canonicalNames) = 0;

    //  An item's values when they have been read; otherwise queues the path
    //  and returns false. stamp is the item's date and size, so an item that
    //  changes is read again.
    virtual bool  TryGet (const std::wstring & path, const std::wstring & stamp, Values & outValues) = 0;

    //  An item's values, read now when they haven't been.
    virtual Values  ReadNow (const std::wstring & path, const std::wstring & stamp) = 0;

    //  Whether values arrived since the last call.
    virtual bool  TakeArrived () = 0;

    //  Whether no item is waiting to be read.
    virtual bool  IsQueueEmpty () = 0;

    //  Clears every item's values, as a folder's change may have changed them.
    virtual void  Clear () = 0;

    //  Every property offered as a column, by title.
    virtual std::vector<Property>  ListViewable () = 0;

    //  A property's title and width by its canonical name; false for a name
    //  missing from the property system.
    virtual bool  TryDescribe (const std::wstring & canonicalName, Property & outProperty) = 0;
};
