#pragma once

#include "Pch.h"

#include "FixtureProvider.h"
#include "Core/PathResolver.h"
#include "Machines/Apple2/Common/SuperSerialCard.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SscFirmware
//
//  The 2 KB ROM of a Super Serial Card for a test: Apple's, or one with only
//  the Pascal 1.1 signature and an ID byte, for a test whose guest reads the
//  signature and drives the 6551 directly.
//
//  Apple's firmware isn't committed. It is read from UnitTest/Fixtures or
//  from <data folder>\Devices\SuperSerialCard, where scripts/FetchRoms.ps1
//  writes it, and a test that needs it fails without it.
//
////////////////////////////////////////////////////////////////////////////////

class SscFirmware
{
public:
    //  The ID byte at $Cn0C: Apple's card, and another serial card.
    static constexpr Byte  kAppleId = 0x31;
    static constexpr Byte  kCloneId = 0x32;

    //  Communications mode and printer mode at 9,600 baud, and the second
    //  bank as the card ships.
    static constexpr const char *  kCommunicationsSw1 = "off off off on on on on";
    static constexpr const char *  kPrinterSw1        = "off off off on off on on";
    static constexpr const char *  kShippedSw2        = "on on off on off off off";


    static std::vector<Byte>  Require()
    {
        FixtureProvider        fixtures;
        std::filesystem::path  folder = PathResolver::GetDataFolder() / L"Devices" / L"SuperSerialCard";
        std::vector<uint8_t>   bytes;
        HRESULT                hr     = fixtures.OpenFixture (kpszFileName, bytes);



        if (FAILED (hr))
        {
            std::ifstream  in (folder / kpszFileName, std::ios::binary);

            bytes.assign (std::istreambuf_iterator<char> (in), std::istreambuf_iterator<char>());
        }

        Microsoft::VisualStudio::CppUnitTestFramework::Assert::AreEqual (SuperSerialCard::kFirmwareSize, bytes.size(), std::format (
            L"Apple's Super Serial Card firmware is REQUIRED by this case and isn't in UnitTest/Fixtures "
            L"or {}. To get it, run scripts/FetchRoms.ps1", folder.wstring()).c_str());

        return std::vector<Byte> (bytes.begin(), bytes.end());
    }


    //  The path of Apple's firmware, for a slot's configuration.
    static std::string  RequirePath()
    {
        std::filesystem::path  path = std::filesystem::path (FixtureProvider().GetRoot()) / kpszFileName;



        (void) Require();
        path = std::filesystem::exists (path) ? path : PathResolver::GetDataFolder() / L"Devices" / L"SuperSerialCard" / kpszFileName;

        return path.string();
    }


    static std::vector<Byte>  MakeSignatureOnly (Byte id = kAppleId)
    {
        std::vector<Byte>  rom (SuperSerialCard::kFirmwareSize, 0xFF);



        rom[SuperSerialCard::kFirmwarePageOffset + 0x05] = 0x38;
        rom[SuperSerialCard::kFirmwarePageOffset + 0x07] = 0x18;
        rom[SuperSerialCard::kFirmwarePageOffset + 0x0B] = 0x01;
        rom[SuperSerialCard::kFirmwarePageOffset + 0x0C] = id;

        return rom;
    }


private:
    static constexpr const char *  kpszFileName = "SSC.rom";
};
