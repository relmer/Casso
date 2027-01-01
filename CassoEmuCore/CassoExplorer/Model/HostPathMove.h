#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  HostPathMove
//
//  The paths affected when a file or folder is renamed: the item itself and
//  everything in it.
//
//  A path can have steps into a disk image after a bar, as in
//  C:\Disks\a.hdv|#2.po, and these are affected with the image.
//
////////////////////////////////////////////////////////////////////////////////

class HostPathMove
{
public:

    enum class Effect
    {
        None,
        Moved,

        //  The path of an item that the renamed one replaced.
        Replaced,
    };

    HostPathMove () = default;
    HostPathMove (const std::wstring & folder, const std::wstring & oldName, const std::wstring & newName);

    //  Changes a path that moved to its new one. Only the renamed part is
    //  replaced, so the folder's case stays as it is in the path.
    Effect  Apply (std::wstring & inOutPath) const;

private:

    static bool  IsAtOrIn (const std::wstring & path, const std::wstring & top);

    std::wstring  m_from;
    std::wstring  m_to;
    std::wstring  m_newName;
    bool          m_isCaseOnly = false;
};
