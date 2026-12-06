#include "Pch.h"
#include "Disassembler.h"
#include "FileTypes/AddressNames.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  AddressNamesTests
//
//  The tables a disassembly uses, checked at addresses where a wrong
//  choice between two names would be visible.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (AddressNamesTests)
{
public:

    static std::string GetName (const std::map<Word, std::string> & names, Word address)
    {
        auto  found = names.find (address);



        return (found == names.end()) ? std::string() : found->second;
    }



    static std::string GetLongName (uint32_t address)
    {
        const AddressNameTables  & tables = AddressNames::Get (AddressNameOs::None);
        auto                       found  = tables.longNames.find (address);



        return (found == tables.longNames.end()) ? std::string() : found->second;
    }



    TEST_METHOD (ReadAndWriteNamesDiffer_WhereTheSwitchesDo)
    {
        const AddressNameTables  & tables = AddressNames::Get (AddressNameOs::None);



        Assert::AreEqual (std::string ("KBD"),        GetName (tables.names,      0xC000));
        Assert::AreEqual (std::string ("80STOREOFF"), GetName (tables.writeNames, 0xC000));
        Assert::AreEqual (std::string ("RDIOUDIS"),   GetName (tables.names,      0xC07E));
        Assert::AreEqual (std::string ("SETIOUDIS"),  GetName (tables.writeNames, 0xC07E));
        Assert::AreEqual (std::string ("RDDHIRES"),   GetName (tables.names,      0xC07F));
        Assert::AreEqual (std::string ("CLRIOUDIS"),  GetName (tables.writeNames, 0xC07F));
    }



    TEST_METHOD (IieNames_ReplaceTheAnnunciators)
    {
        const AddressNameTables  & tables = AddressNames::Get (AddressNameOs::None);



        Assert::AreEqual (std::string ("DHIRESON"),  GetName (tables.names, 0xC05E));
        Assert::AreEqual (std::string ("DHIRESOFF"), GetName (tables.names, 0xC05F));
        Assert::AreEqual (std::string ("COUT"),      GetName (tables.names, 0xFDED), L"the Monitor table is the base");
        Assert::AreEqual (std::string ("AUXMOVE"),   GetName (tables.names, 0xC311));
        Assert::AreEqual (std::string ("XFER"),      GetName (tables.names, 0xC314));
    }



    TEST_METHOD (SlotNames_AreSlotSixsDiskIiNames)
    {
        const AddressNameTables  & tables = AddressNames::Get (AddressNameOs::None);



        Assert::AreEqual ((size_t) 16, tables.slotNames.size());
        Assert::AreEqual (GetName (tables.names, 0xC0EC), GetName (tables.slotNames, 0xC08C));
        Assert::AreEqual (std::string ("Q6L"),             GetName (tables.slotNames, 0xC08C));
        Assert::AreEqual (std::string ("PHASE0OFF"),       GetName (tables.slotNames, 0xC080));
    }



    TEST_METHOD (OperatingSystemNames_OnlyForTheirVolumes)
    {
        Assert::AreEqual (std::string ("MLI"),    GetName (AddressNames::Get (AddressNameOs::ProDos).names, 0xBF00));
        Assert::AreEqual (std::string ("RWTS"),   GetName (AddressNames::Get (AddressNameOs::Dos33).names,  0x03D9));
        Assert::AreEqual (std::string(),          GetName (AddressNames::Get (AddressNameOs::Dos33).names,  0xBF00));
        Assert::AreEqual (std::string(),          GetName (AddressNames::Get (AddressNameOs::None).names,   0x03D9));
    }



    TEST_METHOD (IigsNames_RegistersAndBankE1Vectors)
    {
        const AddressNameTables  & tables = AddressNames::Get (AddressNameOs::None);



        Assert::AreEqual (std::string ("NEWVIDEO"),  GetName (tables.names, 0xC029));
        Assert::AreEqual (std::string ("SHADOW"),    GetName (tables.names, 0xC035));
        Assert::AreEqual (std::string ("STATEREG"),  GetName (tables.names, 0xC068));
        Assert::AreEqual (std::string ("DISPATCH1"), GetLongName (0xE10000));
        Assert::AreEqual (std::string ("IRQ.1SEC"),  GetLongName (0xE10054));
        Assert::AreEqual (std::string ("PRO16MLI"),  GetLongName (0xE100A8));
        Assert::AreEqual (std::string(),             GetLongName (0xE1007C), L"a reserved vector has no name");
    }



    TEST_METHOD (BasicSystemNames_OnlyOnProDosVolumes)
    {
        Assert::AreEqual (std::string ("DOSCMD"),  GetName (AddressNames::Get (AddressNameOs::ProDos).names, 0xBE03));
        Assert::AreEqual (std::string ("GETBUFR"), GetName (AddressNames::Get (AddressNameOs::ProDos).names, 0xBEF5));
        Assert::AreEqual (std::string(),           GetName (AddressNames::Get (AddressNameOs::Dos33).names,  0xBE03));
    }



    TEST_METHOD (SetOptions_PointsAtEveryTable)
    {
        const AddressNameTables  & tables = AddressNames::Get (AddressNameOs::None);
        DisassemblyContext         options;



        AddressNames::SetOptions (tables, options);

        Assert::IsTrue (options.symbols      == &tables.names);
        Assert::IsTrue (options.writeSymbols == &tables.writeNames);
        Assert::IsTrue (options.slotSymbols  == &tables.slotNames);
        Assert::IsTrue (options.longSymbols  == &tables.longNames);
    }
};
