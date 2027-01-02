#include "Pch.h"

#include "Machines/Apple2/Common/UltimaMapPicture.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaMapPicture::Render
//
////////////////////////////////////////////////////////////////////////////////

void UltimaMapPicture::Render (const Source & source, ColorFn getColor, NameFn getName, Paragraph & ioMap)
{
    int                           side    = source.side * source.tilePixels;
    bool                          hasMark = source.column >= 0 && source.row >= 0;
    std::array<uint32_t, kKinds>  colors  = {};



    for (int tile = 0; tile < kKinds; tile++)
    {
        colors[(size_t) tile] = getColor ((Byte) tile);
    }

    ioMap.width   = side;
    ioMap.height  = side;
    ioMap.pingX   = hasMark ? source.column * source.tilePixels + source.tilePixels / 2 : -1;
    ioMap.pingY   = hasMark ? source.row    * source.tilePixels + source.tilePixels / 2 : -1;
    ioMap.canZoom = true;

    SetTips   (source, colors, getName, ioMap);
    DrawTiles (source, colors, ioMap);

    if (hasMark)
    {
        DrawMark (source, ioMap);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaMapPicture::SetTips
//
//  A tip for each kind of tile, one for a tile that couldn't be read, and one
//  for the tile with the party on it.
//
////////////////////////////////////////////////////////////////////////////////

void UltimaMapPicture::SetTips (const Source & source, const std::array<uint32_t, kKinds> & colors, NameFn getName, Paragraph & ioMap)
{
    size_t      marked = (size_t) source.row * (size_t) source.side + (size_t) source.column;
    bool        isOn   = source.column >= 0 && source.column < source.side && source.row >= 0 && source.row < source.side;
    PictureTip  tip;



    ioMap.tipCell    = source.tilePixels;
    ioMap.tipLeft    = 0;
    ioMap.tipTop     = 0;
    ioMap.tipColumns = source.side;
    ioMap.tips.clear();
    ioMap.tipKinds.assign (source.tiles.begin(), source.tiles.end());

    for (int tile = 0; tile < kKinds; tile++)
    {
        tip.lines = { { colors[(size_t) tile], getName ((Byte) tile) } };
        ioMap.tips.push_back (tip);
    }

    tip.lines = { { kHatchedSwatch, L"Couldn't be read" } };
    ioMap.tips.push_back (tip);

    for (size_t i = 0; i < source.lost.size(); i++)
    {
        ioMap.tipKinds[i] = source.lost[i] ? (uint16_t) kLostKind : ioMap.tipKinds[i];
    }

    if (isOn && ioMap.tipKinds[marked] != kLostKind)
    {
        tip = ioMap.tips[ioMap.tipKinds[marked]];
        tip.lines.insert (tip.lines.begin(), { kMark, source.markName });
        ioMap.tips.push_back (tip);
        ioMap.tipKinds[marked] = (uint16_t) kMarkKind;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaMapPicture::DrawTiles
//
////////////////////////////////////////////////////////////////////////////////

void UltimaMapPicture::DrawTiles (const Source & source, const std::array<uint32_t, kKinds> & colors, Paragraph & ioMap)
{
    size_t             side  = (size_t) ioMap.width;
    size_t             index = 0;
    std::vector<bool>  lost  = source.lost;
    uint32_t         * pixel = nullptr;



    lost.resize (source.tiles.size());
    ioMap.picture.assign (side * side, kMarkEdge);
    pixel = ioMap.picture.data();

    for (int row = 0; row < ioMap.height; row++)
    {
        for (int column = 0; column < source.side; column++)
        {
            index = (size_t) (row / source.tilePixels) * (size_t) source.side + (size_t) column;

            for (int x = column * source.tilePixels; x < (column + 1) * source.tilePixels; x++)
            {
                *pixel++ = !lost[index] ? colors[source.tiles[index]] : ((x + row) / kStripeWidth) % 2 == 0 ? kHatchDark : kHatchLight;
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaMapPicture::DrawMark
//
////////////////////////////////////////////////////////////////////////////////

void UltimaMapPicture::DrawMark (const Source & source, Paragraph & ioMap)
{
    int  left = (source.column - source.markTiles / 2) * source.tilePixels;
    int  top  = (source.row    - source.markTiles / 2) * source.tilePixels;
    int  size = source.markTiles * source.tilePixels;



    for (int row = (std::max) (0, top); row < (std::min) (ioMap.height, top + size); row++)
    {
        for (int column = (std::max) (0, left); column < (std::min) (ioMap.width, left + size); column++)
        {
            bool  isEdge = row == top || column == left || row == top + size - 1 || column == left + size - 1;

            ioMap.picture[(size_t) row * (size_t) ioMap.width + (size_t) column] = isEdge ? kMarkEdge : kMark;
        }
    }
}
