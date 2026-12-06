#include "Pch.h"

#include "FileTypes/AddressNames.h"
#include "Debugger/RomSymbols.h"
#include "Disassembler.h"





//  The //e's names for addresses where the Monitor table has another name.
//  $C05E and $C05F switch double hi-res; a read of $C07E reports IOUDIS and
//  of $C07F double hi-res. Sources: Apple IIe Technical Reference Manual,
//  chapter 2; Apple IIc Technical Note #9.
static constexpr std::pair<Word, const char *>  s_kIieNames[] =
{
    { 0xC05E, "DHIRESON" },     { 0xC05F, "DHIRESOFF" },
    { 0xC07E, "RDIOUDIS" },     { 0xC07F, "RDDHIRES" },
};


//  Stores to an address whose read is something else: a read of $C000 is the
//  keyboard, and a write turns 80STORE off. Sources: Apple IIe Technical
//  Reference Manual, chapter 4; Apple IIc Technical Note #9.
static constexpr std::pair<Word, const char *>  s_kWriteNames[] =
{
    { 0xC000, "80STOREOFF" },   { 0xC07E, "SETIOUDIS" },    { 0xC07F, "CLRIOUDIS" },
};


//  The //e firmware's documented entry points outside the Monitor. Source:
//  Apple IIe Technical Reference Manual, Table 3-1 and Table 4-8. The table
//  prints AUXMOVE at $C312; the manual's ROM listing, and Table 2-3 of the
//  Apple IIc Technical Reference Manual, put it at $C311.
static constexpr std::pair<Word, const char *>  s_kIieFirmwareNames[] =
{
    { 0xC305, "BASICIN" },      { 0xC307, "BASICOUT" },
    { 0xC311, "AUXMOVE" },      { 0xC314, "XFER" },
};


//  The IIgs registers at addresses unused on the //e, and $CFFF. Source:
//  Apple IIGS Firmware Reference, appendix E, Table E-2. The Apple IIGS
//  Hardware Reference has the details of each register. $C028 is ROMBANK on
//  the //c's 32K ROM as well.
static constexpr std::pair<Word, const char *>  s_kIigsNames[] =
{
    { 0xC021, "MONOCOLOR" },    { 0xC022, "TBCOLOR" },      { 0xC023, "VGCINT" },       { 0xC024, "MOUSEDATA" },
    { 0xC025, "KEYMODREG" },    { 0xC026, "DATAREG" },      { 0xC027, "KMSTATUS" },     { 0xC028, "ROMBANK" },
    { 0xC029, "NEWVIDEO" },     { 0xC02B, "LANGSEL" },      { 0xC02C, "CHARROM" },      { 0xC02D, "SLTROMSEL" },
    { 0xC02E, "VERTCNT" },      { 0xC02F, "HORIZCNT" },     { 0xC031, "DISKREG" },      { 0xC032, "SCANINT" },
    { 0xC033, "CLOCKDATA" },    { 0xC034, "CLOCKCTL" },     { 0xC035, "SHADOW" },       { 0xC036, "CYAREG" },
    { 0xC037, "DMAREG" },       { 0xC038, "SCCBREG" },      { 0xC039, "SCCAREG" },      { 0xC03A, "SCCBDATA" },
    { 0xC03B, "SCCADATA" },     { 0xC03C, "SOUNDCTL" },     { 0xC03D, "SOUNDDATA" },    { 0xC03E, "SOUNDADRL" },
    { 0xC03F, "SOUNDADRH" },    { 0xC041, "INTEN" },        { 0xC044, "MMDELTAX" },     { 0xC045, "MMDELTAY" },
    { 0xC046, "INTFLAG" },      { 0xC047, "CLRVBLINT" },    { 0xC048, "CLRXYINT" },     { 0xC068, "STATEREG" },
    { 0xC06D, "TESTREG" },      { 0xC06E, "CLRTM" },        { 0xC06F, "ENTM" },         { 0xCFFF, "CLRROM" },
};


//  The IIgs vectors in bank $E1, each a JML but MSGPOINTER, which is a
//  pointer. $E1007C is reserved and has no name. Source: Apple IIGS
//  Firmware Reference, appendix D.
static constexpr std::pair<uint32_t, const char *>  s_kIigsVectors[] =
{
    { 0xE10000, "DISPATCH1" },      { 0xE10004, "DISPATCH2" },      { 0xE10008, "UDISPATCH1" },
    { 0xE1000C, "UDISPATCH2" },     { 0xE10010, "INTMGRV" },        { 0xE10014, "COPMGRV" },
    { 0xE10018, "ABORTMGRV" },      { 0xE1001C, "SYSDMGRV" },       { 0xE10020, "IRQ.APTALK" },
    { 0xE10024, "IRQ.SERIAL" },     { 0xE10028, "IRQ.SCAN" },       { 0xE1002C, "IRQ.SOUND" },
    { 0xE10030, "IRQ.VBL" },        { 0xE10034, "IRQ.MOUSE" },      { 0xE10038, "IRQ.QTR" },
    { 0xE1003C, "IRQ.KBD" },        { 0xE10040, "IRQ.RESPONSE" },   { 0xE10044, "IRQ.SRQ" },
    { 0xE10048, "IRQ.DSKACC" },     { 0xE1004C, "IRQ.FLUSH" },      { 0xE10050, "IRQ.MICRO" },
    { 0xE10054, "IRQ.1SEC" },       { 0xE10058, "IRQ.EXT" },        { 0xE1005C, "IRQ.OTHER" },
    { 0xE10060, "CUPDATE" },        { 0xE10064, "INCBUSYFLG" },     { 0xE10068, "DECBUSYFLG" },
    { 0xE1006C, "BELLVECTOR" },     { 0xE10070, "BREAKVECTOR" },    { 0xE10074, "TRACEVECTOR" },
    { 0xE10078, "STEPVECTOR" },     { 0xE10080, "TOWRITEBR" },      { 0xE10084, "TOREADBR" },
    { 0xE10088, "TOWRITETIME" },    { 0xE1008C, "TOREADTIME" },     { 0xE10090, "TOCTRL.PANEL" },
    { 0xE10094, "TOBRAMSETUP" },    { 0xE10098, "TOPRINTMSG8" },    { 0xE1009C, "TOPRINTMSG16" },
    { 0xE100A0, "CTRLYVECTOR" },    { 0xE100A4, "TOTEXTPG2DA" },    { 0xE100A8, "PRO16MLI" },
    { 0xE100C0, "MSGPOINTER" },
};


//  BASIC.SYSTEM's global page, and the ProDOS global page's interrupt
//  locations, which aren't in the shipped ProDOS table. Source: ProDOS 8
//  Technical Reference Manual, appendix A.3 and section 5.2.3.
static constexpr std::pair<Word, const char *>  s_kProDosNames[] =
{
    { 0xBE00, "CI.ENTRY" },     { 0xBE03, "DOSCMD" },       { 0xBE06, "EXTRNCMD" },     { 0xBE09, "ERROUT" },
    { 0xBE0C, "PRINTERR" },     { 0xBE0F, "ERRCODE" },
    { 0xBE10, "OUTVECT0" },     { 0xBE12, "OUTVECT1" },     { 0xBE14, "OUTVECT2" },     { 0xBE16, "OUTVECT3" },
    { 0xBE18, "OUTVECT4" },     { 0xBE1A, "OUTVECT5" },     { 0xBE1C, "OUTVECT6" },     { 0xBE1E, "OUTVECT7" },
    { 0xBE20, "INVECT0" },      { 0xBE22, "INVECT1" },      { 0xBE24, "INVECT2" },      { 0xBE26, "INVECT3" },
    { 0xBE28, "INVECT4" },      { 0xBE2A, "INVECT5" },      { 0xBE2C, "INVECT6" },      { 0xBE2E, "INVECT7" },
    { 0xBE30, "VECTOUT" },      { 0xBE32, "VECTIN" },       { 0xBE34, "VDOSIO" },       { 0xBE38, "VSYSIO" },
    { 0xBE3C, "DEFSLT" },       { 0xBE3D, "DEFDRV" },       { 0xBE3E, "PREGA" },        { 0xBE3F, "PREGX" },
    { 0xBE40, "PREGY" },        { 0xBE41, "DTRACE" },       { 0xBE42, "STATE" },        { 0xBE43, "EXACTV" },
    { 0xBE44, "IFILACTV" },     { 0xBE45, "OFILACTV" },     { 0xBE46, "PFXACTV" },      { 0xBE47, "DIRFLG" },
    { 0xBE48, "EDIRFLG" },      { 0xBE49, "STRINGS" },      { 0xBE4A, "TBUFPTR" },      { 0xBE4B, "INPTR" },
    { 0xBE4C, "CHRLAST" },      { 0xBE4D, "OPENCNT" },      { 0xBE4E, "EXFILE" },       { 0xBE4F, "CATFLAG" },
    { 0xBE50, "XTRNADDR" },     { 0xBE52, "XLEN" },         { 0xBE53, "XCNUM" },        { 0xBE54, "PBITS" },
    { 0xBE56, "FBITS" },        { 0xBE58, "VADDR" },        { 0xBE5A, "VBYTE" },        { 0xBE5D, "VENDA" },
    { 0xBE5F, "VLNTH" },        { 0xBE61, "VSLOT" },        { 0xBE62, "VDRIV" },        { 0xBE63, "VFELD" },
    { 0xBE65, "VRECD" },        { 0xBE67, "VVOLM" },        { 0xBE68, "VLINE" },        { 0xBE6A, "VTYPE" },
    { 0xBE6B, "VIOSLT" },       { 0xBE6C, "VPATH1" },       { 0xBE6E, "VPATH2" },       { 0xBE70, "GOSYSTEM" },
    { 0xBE8B, "BADCALL" },      { 0xBE9E, "XRETURN" },      { 0xBEF5, "GETBUFR" },      { 0xBEF8, "FREBUFR" },
    { 0xBF80, "INTRUPT1" },     { 0xBF82, "INTRUPT2" },     { 0xBF84, "INTRUPT3" },     { 0xBF86, "INTRUPT4" },
    { 0xBF88, "INTAREG" },      { 0xBF89, "INTXREG" },      { 0xBF8A, "INTYREG" },      { 0xBF8B, "INTSREG" },
    { 0xBF8C, "INTPREG" },      { 0xBF8D, "INTBANKID" },    { 0xBF8E, "INTADDR" },
};





////////////////////////////////////////////////////////////////////////////////
//
//  AddressNames::Get
//
////////////////////////////////////////////////////////////////////////////////

const AddressNameTables & AddressNames::Get (AddressNameOs os)
{
    static const AddressNameTables  s_none   = Make (AddressNameOs::None);
    static const AddressNameTables  s_dos33  = Make (AddressNameOs::Dos33);
    static const AddressNameTables  s_proDos = Make (AddressNameOs::ProDos);



    return (os == AddressNameOs::Dos33)  ? s_dos33
         : (os == AddressNameOs::ProDos) ? s_proDos
                                         : s_none;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddressNames::SetOptions
//
////////////////////////////////////////////////////////////////////////////////

void AddressNames::SetOptions (const AddressNameTables & tables, DisassemblyContext & ioOptions)
{
    ioOptions.symbols      = &tables.names;
    ioOptions.writeSymbols = &tables.writeNames;
    ioOptions.slotSymbols  = &tables.slotNames;
    ioOptions.longSymbols  = &tables.longNames;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddressNames::Make
//
//  The shipped tables first, where the first name for an address is the one
//  used, then this file's names, which replace a shipped name at the same
//  address.
//
////////////////////////////////////////////////////////////////////////////////

AddressNameTables AddressNames::Make (AddressNameOs os)
{
    AddressNameTables  tables;



    AddDebugText (RomSymbols::GetMain (kpszSymbolMachine), tables.names);
    AddDebugText (RomSymbols::GetBasic(), tables.names);

    if (os == AddressNameOs::Dos33)
    {
        AddDebugText (RomSymbols::GetDos33(), tables.names);
    }
    else if (os == AddressNameOs::ProDos)
    {
        AddDebugText (RomSymbols::GetProDos(), tables.names);
    }

    AddSlotNames (tables);

    for (const auto & [address, name] : s_kIieNames)
    {
        tables.names.insert_or_assign (address, name);
    }

    for (const auto & [address, name] : s_kIieFirmwareNames)
    {
        tables.names.insert_or_assign (address, name);
    }

    for (const auto & [address, name] : s_kIigsNames)
    {
        tables.names.insert_or_assign (address, name);
    }

    if (os == AddressNameOs::ProDos)
    {
        for (const auto & [address, name] : s_kProDosNames)
        {
            tables.names.insert_or_assign (address, name);
        }
    }

    for (const auto & [address, name] : s_kIigsVectors)
    {
        tables.longNames.insert_or_assign (address, name);
    }

    for (const auto & [address, name] : s_kWriteNames)
    {
        tables.writeNames.insert_or_assign (address, name);
    }

    return tables;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddressNames::AddDebugText
//
//  Debug file text: a NAME=$ADDR line a symbol, and ; a comment. An address
//  that has a name keeps it.
//
////////////////////////////////////////////////////////////////////////////////

void AddressNames::AddDebugText (const char * text, std::map<Word, std::string> & ioNames)
{
    std::istringstream  stream (text);
    std::string         line;



    while (std::getline (stream, line))
    {
        size_t  equals = line.find ("=$");

        if (line.empty() || line[0] == ';' || equals == std::string::npos)
        {
            continue;
        }

        ioNames.emplace ((Word) std::stoul (line.substr (equals + 2), nullptr, 16), line.substr (0, equals));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddressNames::AddSlotNames
//
//  Code reaches a card's switches as $C080-$C08F indexed by its slot times
//  16. The Disk II is the card a disassembly meets that way, so those
//  addresses take the names slot 6's Disk II switches have.
//
////////////////////////////////////////////////////////////////////////////////

void AddressNames::AddSlotNames (AddressNameTables & ioTables)
{
    for (Word i = 0; i < kSlotIoLength; i++)
    {
        auto  found = ioTables.names.find ((Word) (kSlot6Io + i));

        if (found != ioTables.names.end())
        {
            ioTables.slotNames.emplace ((Word) (kSlotIo + i), found->second);
        }
    }
}
