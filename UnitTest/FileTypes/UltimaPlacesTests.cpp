#include "Pch.h"
#include "../EhmTestHelper.h"
#include "Machines/Apple2/Common/UltimaPlaces.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPlacesTests
//
//  Where the characters or a party are, in words.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (UltimaPlacesTests)
{
public:

    using Game = UltimaSavedGame::Game;


    TEST_METHOD (APartysLocationHasTheMapsName)
    {
        Assert::AreEqual (std::wstring (L"Sosaria (column 44, row 20)"),         UltimaPlaces::GetLocationText (Game::Ultima3, 0, 44, 20));
        Assert::AreEqual (std::wstring (L"Column 44, row 20"),                  UltimaPlaces::GetLocationText (Game::Ultima3, 1, 44, 20));
        Assert::AreEqual (std::wstring (L"Britannia (column 86, row 108)"),      UltimaPlaces::GetLocationText (Game::Ultima4, 0, 86, 108));
        Assert::AreEqual (std::wstring (L"The Underworld (column 74, row 9)"),   UltimaPlaces::GetLocationText (Game::Ultima5, 0xFF, 74, 9));
    }


    TEST_METHOD (EachTransportHasItsName)
    {
        Assert::AreEqual (std::wstring (L"On foot"),       UltimaPlaces::GetTransportName (Game::Ultima3, 0x7E));
        Assert::AreEqual (std::wstring (L"Horse"),         UltimaPlaces::GetTransportName (Game::Ultima3, 0x14));
        Assert::AreEqual (std::wstring (L"Ship"),          UltimaPlaces::GetTransportName (Game::Ultima3, 0x16));
        Assert::AreEqual (std::wstring (L"Transport 1"),   UltimaPlaces::GetTransportName (Game::Ultima3, 1));
        Assert::AreEqual (std::wstring (L"Balloon"),       UltimaPlaces::GetTransportName (Game::Ultima4, 0x18));
        Assert::AreEqual (std::wstring (L"On foot"),       UltimaPlaces::GetTransportName (Game::Ultima5, 0x1C));
        Assert::AreEqual (std::wstring (L"Magic carpet"),  UltimaPlaces::GetTransportName (Game::Ultima5, 0x15));
        Assert::AreEqual (std::wstring (L"Ship"),          UltimaPlaces::GetTransportName (Game::Ultima5, 0x27));
        Assert::AreEqual (std::wstring (L"Skiff"),         UltimaPlaces::GetTransportName (Game::Ultima5, 0x29));
    }


    TEST_METHOD (TheSavedGameLineHasThePlaceAndWhoIsThere)
    {
        Assert::AreEqual (std::wstring (L"Saved game, the party in Britannia (column 86, row 108)"),  UltimaPlaces::GetSavedGameText (Game::Ultima4, true,  0, 86, 108));
        Assert::AreEqual (std::wstring (L"Saved game, the player in 1423 B.C. (column 18, row 20)"), UltimaPlaces::GetSavedGameText (Game::Ultima2, false, 2, 18, 20));
        Assert::AreEqual (std::wstring (L"Saved game, the party at column 44, row 20"),               UltimaPlaces::GetSavedGameText (Game::Ultima3, true,  1, 44, 20));
    }
};
