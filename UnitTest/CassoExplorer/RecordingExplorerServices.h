#pragma once

#include "Pch.h"

#include "FakeRecycleBin.h"
#include "Seams/IContentDetails.h"
#include "Seams/IDiskPictures.h"
#include "Seams/IInfoTips.h"
#include "Seams/IPackagedCommands.h"
#include "Seams/IPropertyColumns.h"
#include "Seams/IShellIcons.h"
#include "Seams/IShellPreview.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Recording services
//
//  A Casso Explorer window's services, as fakes: each stores the arguments
//  of the calls a test checks and returns nothing.
//
////////////////////////////////////////////////////////////////////////////////

class RecordingShellVerbs : public FakeRecycleBin
{
public:
    void  WatchRecycleBin   (HWND, UINT message) override { recycleBinMessage = message; }
    bool  ClipboardHasFiles () const override              { clipboardChecks++; return false; }

    UINT          recycleBinMessage = 0;
    mutable int   clipboardChecks   = 0;
};



class RecordingInfoTips : public IInfoTips
{
public:
    void  Start  (HWND, UINT message) override                    { startMessage = message; }
    bool  TryGet (const std::wstring &, std::wstring &) override  { return false; }
    void  Clear  () override                                      {}

    UINT  startMessage = 0;
};



class BlankShellIcons : public IShellIcons
{
public:
    std::shared_ptr<const DxuiIconImage>  GetForPath (const std::wstring &, bool) override { return nullptr; }
    std::shared_ptr<const DxuiIconImage>  GetForKind (Kind) override                       { return nullptr; }
    void                                  SetSizePx  (int px) override                     { sizePx = px; }

    int  sizePx = 0;
};



//  The list's icons: a disk image has its picture from the pictures set,
//  loaded at once at the size set, and no other item has an icon.
class FakeListIcons : public BlankShellIcons
{
public:
    void  SetPictures (IDiskPictures * p) override { pictures = p; }

    std::shared_ptr<const DxuiIconImage>  GetForDiskImage (const std::wstring & path) override
    {
        return (pictures != nullptr) ? pictures->Load (path, sizePx) : nullptr;
    }

    IDiskPictures  * pictures = nullptr;
};



//  Content view lines and property values, with none read for any item.
class BlankContentDetails : public IContentDetails
{
public:
    void  Start       (HWND, UINT) override                    {}
    bool  TryGet      (const std::wstring &, Slots &) override { return false; }
    bool  TakeArrived () override                              { return false; }
    void  Clear       () override                              {}
};



class BlankPropertyColumns : public IPropertyColumns
{
public:
    void                   Start         (HWND, UINT) override                                             {}
    void                   SetProperties (const std::vector<std::wstring> &) override                      {}
    bool                   TryGet        (const std::wstring &, const std::wstring &, Values &) override   { return false; }
    Values                 ReadNow       (const std::wstring &, const std::wstring &) override             { return Values(); }
    bool                   TakeArrived   () override                                                       { return false; }
    bool                   IsQueueEmpty  () override                                                       { return true; }
    void                   Clear         () override                                                       {}
    std::vector<Property>  ListViewable  () override                                                       { return {}; }
    bool                   TryDescribe   (const std::wstring &, Property &) override                       { return false; }
};



//  Packaged commands and New's choices, with none installed.
class BlankPackagedCommands : public IPackagedCommands
{
public:
    void                    Start             (HWND, UINT) override                                                       {}
    std::vector<Entry>      GetEntries        (const std::vector<std::wstring> &, ItemKind) override                      { return {}; }
    std::vector<Entry>      GetWindowsEntries (const std::vector<std::wstring> &, ItemKind) override                      { return {}; }
    void                    SetItemIds        (std::vector<std::wstring>) override                                        {}
    bool                    GetStartPinEntry  (const std::wstring &, Entry &) override                                    { return false; }
    std::vector<NewChoice>  GetNewChoices     () override                                                                 { return {}; }
    HRESULT                 CreateNew         (HWND, const std::wstring &, const std::wstring &, std::wstring &) override { return E_NOTIMPL; }
    HRESULT                 Invoke            (HWND, const Entry &, const std::vector<std::wstring> &) override           { return E_NOTIMPL; }
};



//  Shell previews, each of which fails to load.
class BlankShellPreview : public IShellPreview
{
public:
    HRESULT   Start           (HWND, UINT) override                                     { return S_OK; }
    uint64_t  Load            (const std::wstring &, const RECT &, COLORREF, COLORREF) override { return ++request; }
    void      SetRect         (const RECT &) override                                   {}
    void      ShowHost        (bool) override                                           {}
    void      Unload          () override                                               {}
    bool      OnHelperMessage (UINT, WPARAM, LPARAM) override                           { return false; }
    bool      TakeResult      (Result &) override                                       { return false; }

    uint64_t  request = 0;
};