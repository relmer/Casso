#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IPackagedCommands
//
//  The commands installed apps and Windows add to File Explorer's first-level
//  context menu, Start's Pin and Unpin, and the shell's New choices.
//
//  A SEAM BECAUSE A TEST MAY NOT CALL THE SHELL. The commands are read from
//  the installed packages' manifests and the registry.
//
////////////////////////////////////////////////////////////////////////////////

class IPackagedCommands
{
public:
    //  The kind of item a registration applies to.
    enum class ItemKind { File, Folder, Background, Drive };

    struct Entry
    {
        std::wstring                                title;
        std::wstring                                icon;       // a "path,index" resource, or empty
        bool                                        enabled = true;
        bool                                        cloud   = false;     // a sync client's group, which has a menu group of its own
        Microsoft::WRL::ComPtr<IExplorerCommand>    command;
        std::string                                 verb;           // a static verb, invoked by name, when there is no command
        std::wstring                                explorerIcon;   // File Explorer's own icon for one of Windows' commands
        std::vector<Entry>                          children;
    };

    //  One of the shell's New choices. The verb is the shell's for it: a
    //  file type's extension, such as ".txt", or NewFolder or NewLink.
    struct NewChoice
    {
        std::wstring  title;
        std::wstring  verb;
    };

    static constexpr const wchar_t *  kNewFolderVerb = L"NewFolder";
    static constexpr const wchar_t *  kNewLinkVerb   = L"NewLink";

    virtual ~IPackagedCommands () = default;

    //  Starts reading the commands and New's choices, and posts `message` to
    //  `notify` once the choices are read.
    virtual void  Start (HWND notify, UINT message) = 0;

    //  Returns the commands that apply to the items; empty until they are
    //  read.
    virtual std::vector<Entry>  GetEntries (const std::vector<std::wstring> & paths, ItemKind kind) = 0;

    //  Returns the Windows commands for the items, in File Explorer's order.
    virtual std::vector<Entry>  GetWindowsEntries (const std::vector<std::wstring> & paths, ItemKind kind) = 0;

    //  The shell items the commands are listed for in place of the paths:
    //  Home's rows, with the commands listed for them there.
    virtual void  SetItemIds (std::vector<std::wstring> ids) = 0;

    //  Returns Start's Pin or Unpin command for one item; false when there is
    //  neither.
    virtual bool  GetStartPinEntry (const std::wstring & path, Entry & outEntry) = 0;

    //  Returns New's choices, in the shell's order; empty until read.
    virtual std::vector<NewChoice>  GetNewChoices () = 0;

    //  Runs a New choice in the folder and returns the path of the item it
    //  created, or an empty path when none can be found.
    virtual HRESULT  CreateNew (HWND owner, const std::wstring & folder, const std::wstring & verb, std::wstring & outPath) = 0;

    virtual HRESULT  Invoke (HWND owner, const Entry & entry, const std::vector<std::wstring> & paths) = 0;
};
