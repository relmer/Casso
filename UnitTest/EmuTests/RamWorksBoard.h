#pragma once

#include "../../CassoEmuCore/Pch.h"

#include "Core/MemoryBus.h"
#include "Devices/RamDevice.h"
#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"
#include "Machines/Apple2/Apple2e/Apple2eMmu.h"
#include "Machines/Apple2/Apple2e/Apple2eSoftSwitchBank.h"
#include "Machines/Apple2/Apple2e/RamWorksCard.h"
#include "Machines/Apple2/Common/LanguageCard.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RamWorksBoard
//
//  A //e's memory with a RamWorks in it: the bus, main RAM, the MMU, the soft
//  switches, the keyboard and the language card, with no processor, ROM or
//  disk. A size of 0 is the //e with no RamWorks. The keyboard device decodes
//  the write switches at $C000-$C00B.
//
////////////////////////////////////////////////////////////////////////////////

struct RamWorksBoard
{
    static constexpr size_t  kBankSize     = 0x10000;
    static constexpr Word    kBankRegister = RamWorksCard::kBankRegister;
    static constexpr Byte    kNotInstalled = 0x20;        // a bank no size here has

    std::unique_ptr<MemoryBus>  busOwner = std::make_unique<MemoryBus>();     // on the heap, since many tests have two boards on the stack
    MemoryBus                 & bus      = *busOwner;
    RamDevice                   mainRam  { 0x0000, 0xBFFF };
    Apple2eMmu                  mmu;
    Apple2eSoftSwitchBank       switches { &bus };
    Apple2eKeyboard             keyboard { &bus };
    LanguageCard                language { bus };
    LanguageCardBank            window   { language };
    RamWorksCard                card;


    explicit RamWorksBoard (int memoryKB)
    {
        HRESULT  hr = S_OK;



        language.SetRomData (std::vector<Byte> (0x3000, 0));

        switches.SetMmu          (&mmu);
        switches.SetLanguageCard (&language);
        language.SetMmu          (&mmu);

        keyboard.SetSoftSwitchSibling (&switches);
        keyboard.SetMmu               (&mmu);
        keyboard.SetLanguageCard      (&language);

        hr = mmu.Initialize (&bus, &mainRam, nullptr, nullptr, nullptr, &switches);
        IGNORE_RETURN_VALUE (hr, S_OK);

        mmu.SetLanguageCard (&language);

        bus.AddDevice (&keyboard);
        bus.AddDevice (&switches);
        bus.AddDevice (&language);
        bus.AddDevice (&window);

        if (memoryKB > 0)
        {
            card.Connect (mmu, memoryKB);
        }
    }


    void  Touch  (const std::vector<Word> & addresses)  { for (Word address : addresses) { bus.WriteByte (address, 0); } }
    void  Select (Byte bank)                            { bus.WriteByte (kBankRegister, bank); }


    //  Every byte of the banks other than 0, bank 0 and main RAM.
    std::vector<Byte>  GetAllMemory()
    {
        std::span<const Byte>  banks = mmu.GetAuxBankRam();
        std::vector<Byte>      all   (banks.begin(), banks.end());



        all.insert (all.end(), mmu.GetAuxBuffer(), mmu.GetAuxBuffer() + kBankSize);
        all.insert (all.end(), mainRam.GetData(),  mainRam.GetData() + 0xC000);

        for (bool isAux : { false, true })
        {
            all.insert (all.end(), language.GetBank1   (isAux), language.GetBank1   (isAux) + 0x1000);
            all.insert (all.end(), language.GetBank2   (isAux), language.GetBank2   (isAux) + 0x1000);
            all.insert (all.end(), language.GetHighRam (isAux), language.GetHighRam (isAux) + 0x2000);
        }

        return all;
    }
};
