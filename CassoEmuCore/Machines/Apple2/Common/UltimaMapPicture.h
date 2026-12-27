#pragma once

#include "Pch.h"

#include "FileTypes/DecodedFile.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaMapPicture
//
//  A square map of an Ultima as a picture: each tile a square in its color,
//  striped where its sector couldn't be read, and the party or the player a
//  white square with a black edge and a ping. Each tile has a tip.
//
////////////////////////////////////////////////////////////////////////////////

class UltimaMapPicture
{
public:
    static constexpr uint32_t  kMark = 0xFFFFFFFF;

    struct Source
    {
        int                     side       = 0;      // of the map, in tiles
        int                     tilePixels = 1;
        int                     markTiles  = 1;      // the width of the mark, in tiles
        int                     column     = -1;     // of the party, or -1 for no mark
        int                     row        = -1;
        const wchar_t         * markName   = L"The party";
        std::vector<Byte>       tiles;               // row by row
        std::vector<bool>       lost;                // the tiles that couldn't be read; empty for none
    };

    using ColorFn = uint32_t (*) (Byte tile);
    using NameFn  = std::wstring (*) (Byte tile);

    static void  Render (const Source & source, ColorFn getColor, NameFn getName, Paragraph & ioMap);

private:
    static constexpr int       kKinds       = 256;           // of tile
    static constexpr int       kLostKind    = kKinds;
    static constexpr int       kMarkKind    = kKinds + 1;
    static constexpr int       kStripeWidth = 2;
    static constexpr uint32_t  kMarkEdge    = 0xFF000000;
    static constexpr uint32_t  kHatchDark   = 0xFF282828;
    static constexpr uint32_t  kHatchLight  = 0xFFC8C8C8;

    static void  SetTips   (const Source & source, const std::array<uint32_t, kKinds> & colors, NameFn getName, Paragraph & ioMap);
    static void  DrawTiles (const Source & source, const std::array<uint32_t, kKinds> & colors, Paragraph & ioMap);
    static void  DrawMark  (const Source & source, Paragraph & ioMap);
};
