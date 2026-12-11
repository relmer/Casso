#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Location
//
//  What a tab is looking at: a host folder, a disk image, a directory inside
//  one, one of the tree's roots, the Recycle Bin, a drive of a linked Apple,
//  or any other folder the shell has, such as Gallery or Network. The image
//  path is a host path; the inner path is the directory's name as the
//  volume stores it. A root's path is its id in the tree, such as
//  TreeModel::kThisPcRootId, and the Recycle Bin's is its id in the tree.
//  An Apple drive's path is its id in the tree, link:<name>|<slot>,<drive>,
//  and its inner path the directory. A shell folder's path is the shell's
//  parsing name for it, which isn't a readable path, so the location also
//  has the folder's display label. Two locations are compared without the
//  label. A
//  partition list's `system` is the VolumeKind, as a number, of the volumes
//  it lists, as one of the tree's groups lists them, or 0 for every volume.
//
////////////////////////////////////////////////////////////////////////////////

struct Location
{
    //  A partition is the list of the volumes in a partition of an image.
    enum class Kind { None, HostFolder, DiskImage, DiskDirectory, Root, RecycleBin, ShellFolder, AppleDrive, Partition };

    Kind          kind      = Kind::None;
    std::wstring  path;
    std::string   innerPath;
    std::wstring  label;
    int           system    = 0;

    bool operator== (const Location & other) const
    {
        return kind == other.kind
            && system == other.system
            && _wcsicmp (path.c_str(), other.path.c_str()) == 0
            && _stricmp (innerPath.c_str(), other.innerPath.c_str()) == 0;
    }

    bool operator!= (const Location & other) const { return !(*this == other); }

    static Location  MakeHostFolder    (const std::wstring & path)                              { return Location { Kind::HostFolder,    path, std::string() }; }
    static Location  MakeDiskImage     (const std::wstring & path)                              { return Location { Kind::DiskImage,     path, std::string() }; }
    static Location  MakePartition     (const std::wstring & path)                              { return Location { Kind::Partition,     path, std::string() }; }
    static Location  MakeSystemGroup   (const std::wstring & path, int system)                  { return Location { Kind::DiskImage,     path, std::string(), std::wstring(), system }; }
    static Location  MakeDiskDirectory (const std::wstring & path, const std::string & inner)   { return Location { Kind::DiskDirectory, path, inner }; }
    static Location  MakeRoot          (const std::wstring & id)                                { return Location { Kind::Root,          id,   std::string() }; }
    static Location  MakeRecycleBin    ()                                                       { return Location { Kind::RecycleBin,    kRecycleBinId, std::string() }; }
    static Location  MakeShellFolder   (const std::wstring & id, const std::wstring & label)    { return Location { Kind::ShellFolder,   id,   std::string(), label }; }
    static Location  MakeAppleDrive    (const std::wstring & id, const std::string & inner)     { return Location { Kind::AppleDrive,    id,   inner }; }

    //  Whether text is the shell's own name for a folder rather than a path:
    //  a class id ("::{...}") or a shell: name.
    static bool      IsShellName       (const std::wstring & text)                              { return text.starts_with (L"::") || _wcsnicmp (text.c_str(), L"shell:", 6) == 0; }

    static constexpr const wchar_t *  kRecycleBinId = L"bin:";
};
