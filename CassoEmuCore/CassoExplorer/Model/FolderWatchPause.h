#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FolderWatchPause
//
//  Closes the watches at or below some folders, in every window, until this
//  goes out of scope. Windows fails a move or rename of a folder, including a
//  move to the Recycle Bin, with "access denied" while a folder inside it is
//  open, and a watched folder is open.
//
////////////////////////////////////////////////////////////////////////////////

class FolderWatchPause
{
public:
    FolderWatchPause  () = default;
    ~FolderWatchPause ();

    FolderWatchPause (const FolderWatchPause &) = delete;
    FolderWatchPause &  operator= (const FolderWatchPause &) = delete;

    void  Start (const std::vector<std::wstring> & paths);
    void  Stop  ();

private:
    std::vector<std::wstring>  m_paths;
};
