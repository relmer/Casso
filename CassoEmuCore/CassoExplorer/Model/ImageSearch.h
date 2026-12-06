#pragma once

#include "Pch.h"

#include "Seams/IShellItemVerbs.h"

class IDiskFileIo;
class SearchExpression;





////////////////////////////////////////////////////////////////////////////////
//
//  ImageSearch
//
//  A search inside one disk image: every directory, the volume's first, as
//  far as the limits allow, and each file tested against the query. A file in
//  an image has its name, its size and its file system's modified date, and
//  for File contents the text of its preview, read only for a term that tests
//  it. An image that can't be read has no matches.
//
////////////////////////////////////////////////////////////////////////////////

class ImageSearch
{
public:
    //  In one image, so a looping catalog cannot run on.
    static constexpr size_t  kMaxDirectories = 256;

    //  Appends matches until outItems has maxItems or isStopped returns true,
    //  which is checked before each file. An empty isStopped never stops.
    static void  Search (IDiskFileIo                                    & fileIo,
                         const std::wstring                             & image,
                         const SearchExpression                         & expression,
                         size_t                                           maxItems,
                         const std::function<bool ()>                   & isStopped,
                         std::vector<IShellItemVerbs::ShellFolderItem>  & outItems);
};
