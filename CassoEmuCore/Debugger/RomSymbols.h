#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  RomSymbols
//
//  The shipped symbol tables, as Casso debug file text: the Monitor, zero
//  page and I/O names of each machine, Applesoft's entry points, and the
//  DOS 3.3 and ProDOS entry points. Names and addresses come from Apple's
//  published reference manuals, listed in RomSymbols.cpp.
//
////////////////////////////////////////////////////////////////////////////////

class RomSymbols
{
public:
    // The Main table for a machine, chosen from its name: the //e and //c
    // tables add the memory-management and video switches of those machines,
    // and the Apple /// table replaces the Monitor table.
    static const char *  GetMain    (const std::string & machineName);

    // The labels that are for the ROM alone, not for RAM at its addresses,
    // or null for a machine whose Main table has its ROM's labels.
    static const char *  GetRomOnly (const std::string & machineName);

    // An Apple /// has no Applesoft, DOS 3.3 or ProDOS. In its Apple II
    // emulation the machine's name is an Apple II's.
    static bool          IsApple3   (const std::string & machineName);

    static const char *  GetBasic   ();
    static const char *  GetDos33   ();
    static const char *  GetProDos  ();

private:
    static bool         IsIie    (const std::string & machineName);
    static bool         IsIic    (const std::string & machineName);
    static std::string  MakeIic  (const std::string & iie);
};
