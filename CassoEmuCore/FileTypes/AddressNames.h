#pragma once

#include "Pch.h"


struct DisassemblyOptions;





////////////////////////////////////////////////////////////////////////////////
//
//  AddressNameTables
//
//  The names written in place of addresses in a disassembly. `names` covers
//  any access; `writeNames` the stores whose switch differs from what a read
//  of the address returns; `slotNames` $C080-$C08F indexed by the slot; and
//  `longNames` the 65816's 24-bit addresses.
//
////////////////////////////////////////////////////////////////////////////////

struct AddressNameTables
{
    std::map<Word, std::string>      names;
    std::map<Word, std::string>      writeNames;
    std::map<Word, std::string>      slotNames;
    std::map<uint32_t, std::string>  longNames;
};


//  The operating system whose entry points get names in a disassembly.
enum class AddressNameOs
{
    None,
    Dos33,
    ProDos,
};





////////////////////////////////////////////////////////////////////////////////
//
//  AddressNames
//
//  The address names for a disassembly of any Apple II program: the shipped
//  Monitor, //e and Applesoft tables, then what a disassembly adds to them
//  from Apple's published references.
//
////////////////////////////////////////////////////////////////////////////////

class AddressNames
{
public:
    static const AddressNameTables &  Get        (AddressNameOs os);
    static void                       SetOptions (const AddressNameTables & tables, DisassemblyOptions & ioOptions);

private:
    static AddressNameTables  Make         (AddressNameOs os);
    static void               AddDebugText (const char * text, std::map<Word, std::string> & ioNames);
    static void               AddSlotNames (AddressNameTables & ioTables);

    //  The machine whose Monitor and switch names form the base.
    static constexpr const char *  kpszSymbolMachine = "Apple //e";

    //  Slot 6's Disk II switches, and the first of a slot card's.
    static constexpr Word  kSlot6Io      = 0xC0E0;
    static constexpr Word  kSlotIo       = 0xC080;
    static constexpr Word  kSlotIoLength = 0x10;
};
