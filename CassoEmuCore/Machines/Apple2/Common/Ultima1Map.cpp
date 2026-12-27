#include "Pch.h"

#include "Machines/Apple2/Common/Ultima1Map.h"
#include "Machines/Apple2/Common/UltimaMapPicture.h"
#include "Machines/Apple2/Common/ProDosVolume.h"





//  The tiles, with the color the map draws each in and its name in a tip.
//  Each continent has two castles, eight towns, two signposts and nine
//  dungeons, and the castle next to the player's start was checked against
//  the game's screen.
static constexpr struct { uint32_t argb; const wchar_t * pszName; } s_kTiles[] =
{
    { 0xFF2846AA, L"Water"     },
    { 0xFF5AAA46, L"Grass"     },
    { 0xFF1E692D, L"Forest"    },
    { 0xFF7D7369, L"Mountains" },
    { 0xFFFFFFFF, L"Castle"    },
    { 0xFFFFD200, L"Signpost"  },
    { 0xFFDC50DC, L"Town"      },
    { 0xFFDC3C3C, L"Dungeon"   },
};

static constexpr const wchar_t * s_kContinents[] = { L"The Lands of Lord British", L"The Lands of the Feudal Lords",
                                                     L"The Lands of the Dark Unknown", L"The Lands of Danger and Despair" };

static constexpr uint32_t  s_kPartyMark  = 0xFFFFFFFF;
static constexpr uint32_t  s_kPartyEdge  = 0xFF000000;
static constexpr int       s_kTilePixels = 6;





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Map::TryUnpack
//
//  Each continent from its run-length code. False when the table points
//  outside the file, or a continent doesn't come to exactly 64 by 64 tiles
//  before its zero byte.
//
////////////////////////////////////////////////////////////////////////////////

bool Ultima1Map::TryUnpack (std::span<const Byte> gen, std::array<Continent, kContinents> & outContinents)
{
    constexpr size_t  kTiles     = (size_t) kMapSide * kMapSide;
    constexpr int     kCountBits = 3;
    constexpr Byte    kTileMask  = 0x07;



    if (gen.size() < kTableAt + kContinents * 2)
    {
        return false;
    }

    for (int k = 0; k < kContinents; k++)
    {
        size_t       at        = kTableAt + (size_t) (gen[kTableAt + (size_t) k * 2] | gen[kTableAt + (size_t) k * 2 + 1] << 8);
        Continent  & continent = outContinents[(size_t) k];

        continent.clear();

        while (at < gen.size() && gen[at] != 0 && continent.size() <= kTiles)
        {
            continent.insert (continent.end(), (size_t) (gen[at] >> kCountBits), (Byte) (gen[at] & kTileMask));
            at++;
        }

        if (at >= gen.size() || continent.size() != kTiles)
        {
            return false;
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Map::TryReadGameDisk
//
////////////////////////////////////////////////////////////////////////////////

bool Ultima1Map::TryReadGameDisk (const std::vector<Byte> & sectors, std::array<Continent, kContinents> & outContinents)
{
    ProDosVolume  volume (sectors);
    FilePayload   gen;
    HRESULT       hr     = volume.Read (FilePath::Parse ("GEN"), gen);



    return SUCCEEDED (hr) && TryUnpack (gen.bytes, outContinents);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Map::IsGameDisk
//
////////////////////////////////////////////////////////////////////////////////

bool Ultima1Map::IsGameDisk (const std::vector<Byte> & sectors)
{
    std::array<Continent, kContinents>  continents;



    return TryReadGameDisk (sectors, continents);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Map::GetContinentName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring Ultima1Map::GetContinentName (int continent)
{
    return (continent >= 0 && continent < kContinents) ? s_kContinents[continent] : std::format (L"Continent {}", continent);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Map::GetTileName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring Ultima1Map::GetTileName (Byte tile)
{
    return tile < std::size (s_kTiles) ? s_kTiles[tile].pszName : std::format (L"Tile {}", tile);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Map::GetTileColor
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Ultima1Map::GetTileColor (Byte tile)
{
    return tile < std::size (s_kTiles) ? s_kTiles[tile].argb : s_kPartyEdge;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Map::RenderMap
//
//  Each tile s_kTilePixels square in its color, with a tip of its column,
//  row and name. The player, when partyX isn't negative, is a white square
//  with a black edge and a ping.
//
////////////////////////////////////////////////////////////////////////////////

void Ultima1Map::RenderMap (const Continent & tiles, int partyX, int partyY, Paragraph & ioMap)
{
    UltimaMapPicture::Source  source;



    source.side       = kMapSide;
    source.tilePixels = s_kTilePixels;
    source.column     = partyX;
    source.row        = partyY;
    source.markName   = L"The player";
    source.tiles.assign (tiles.begin(), tiles.end());

    UltimaMapPicture::Render (source, GetTileColor, GetTileName, ioMap);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Map::AddLegend
//
////////////////////////////////////////////////////////////////////////////////

void Ultima1Map::AddLegend (std::vector<Paragraph> & ioParagraphs, bool hasPlayer)
{
    Paragraph  legend;



    if (hasPlayer)
    {
        legend.runs.push_back (Run { L"Player", false, false, false, RunColor::Muted, s_kPartyMark });
    }

    for (const auto & known : s_kTiles)
    {
        legend.runs.push_back (Run { known.pszName, false, false, false, RunColor::Muted, known.argb });
    }

    legend.isLegend = true;
    ioParagraphs.push_back (std::move (legend));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Map::MakeLine
//
//  A paragraph of one run, bold or muted.
//
////////////////////////////////////////////////////////////////////////////////

Paragraph Ultima1Map::MakeLine (const std::wstring & text, bool isBold)
{
    Paragraph  line;



    line.runs.push_back (isBold ? Run { text, true } : Run { text, false, false, false, RunColor::Muted });

    return line;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1Map::DecodeGameDisk
//
//  A heading, each continent by name and its map, then the legend.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ultima1Map::DecodeGameDisk (const std::vector<Byte> & sectors, DecodedFile & outFile)
{
    HRESULT                             hr         = S_OK;
    std::array<Continent, kContinents>  continents;
    bool                                isRead     = false;



    isRead = TryReadGameDisk (sectors, continents);
    CBREx (isRead, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outFile        = DecodedFile();
    outFile.format   = FileFormat::UltimaSave;
    outFile.kind     = DecodedFile::Kind::Document;
    outFile.viewName = L"Map";

    outFile.paragraphs.push_back (MakeLine (L"Ultima I: The Beginning", true));
    outFile.paragraphs.push_back (MakeLine (L"Game disk, the world's four continents", false));

    for (int k = 0; k < kContinents; k++)
    {
        Paragraph  map;

        RenderMap (continents[(size_t) k], -1, -1, map);

        outFile.paragraphs.push_back (Paragraph());
        outFile.paragraphs.push_back (MakeLine (GetContinentName (k), true));
        outFile.paragraphs.push_back (std::move (map));
    }

    AddLegend (outFile.paragraphs, false);

Error:
    return hr;
}
