#include "Pch.h"

#include "Ca65Processor.h"
#include "InstructionSetProvider.h"
#include "Utils.h"



static constexpr int32_t  s_kSetNone    = 0x0001;
static constexpr int32_t  s_kSet6502    = 0x0002;
static constexpr int32_t  s_kSet6502X   = 0x0004;
static constexpr int32_t  s_kSet6502Dtv = 0x0008;
static constexpr int32_t  s_kSet65SC02  = 0x0010;
static constexpr int32_t  s_kSet65C02   = 0x0020;
static constexpr int32_t  s_kSet65816   = 0x0040;
static constexpr int32_t  s_kSetSweet16 = 0x0080;
static constexpr int32_t  s_kSetHuC6280 = 0x0100;
static constexpr int32_t  s_kSetM740    = 0x0200;
static constexpr int32_t  s_kSet4510    = 0x0400;
static constexpr int32_t  s_kSet45GS02  = 0x0800;
static constexpr int32_t  s_kSetW65C02  = 0x1000;
static constexpr int32_t  s_kSet65CE02  = 0x2000;



static constexpr Ca65Processor::Constant  s_kConstants[] =
{
    { "CPU_ISET_NONE",    s_kSetNone                                                            },
    { "CPU_ISET_6502",    s_kSet6502                                                            },
    { "CPU_ISET_6502X",   s_kSet6502X                                                           },
    { "CPU_ISET_6502DTV", s_kSet6502Dtv                                                         },
    { "CPU_ISET_65SC02",  s_kSet65SC02                                                          },
    { "CPU_ISET_65C02",   s_kSet65C02                                                           },
    { "CPU_ISET_65816",   s_kSet65816                                                           },
    { "CPU_ISET_SWEET16", s_kSetSweet16                                                         },
    { "CPU_ISET_HUC6280", s_kSetHuC6280                                                         },
    { "CPU_ISET_M740",    s_kSetM740                                                            },
    { "CPU_ISET_4510",    s_kSet4510                                                            },
    { "CPU_ISET_45GS02",  s_kSet45GS02                                                          },
    { "CPU_ISET_W65C02",  s_kSetW65C02                                                          },
    { "CPU_ISET_65CE02",  s_kSet65CE02                                                          },
    { "CPU_NONE",         s_kSetNone                                                            },
    { "CPU_6502",         s_kSet6502                                                            },
    { "CPU_6502X",        s_kSet6502X | s_kSet6502                                              },
    { "CPU_6502DTV",      s_kSet6502Dtv | s_kSet6502                                            },
    { "CPU_65SC02",       s_kSet65SC02 | s_kSet6502                                             },
    { "CPU_65C02",        s_kSet65C02 | s_kSet6502 | s_kSet65SC02                               },
    { "CPU_65816",        s_kSet65816 | s_kSet6502 | s_kSet65SC02                               },
    { "CPU_SWEET16",      s_kSetSweet16                                                         },
    { "CPU_HUC6280",      s_kSetHuC6280 | s_kSet6502 | s_kSet65SC02 | s_kSet65C02               },
    { "CPU_M740",         s_kSetM740 | s_kSet6502                                               },
    { "CPU_4510",         s_kSet4510 | s_kSet6502 | s_kSet65C02 | s_kSet65CE02                  },
    { "CPU_45GS02",       s_kSet45GS02 | s_kSet6502 | s_kSet65C02 | s_kSet65CE02 | s_kSet4510   },
    { "CPU_W65C02",       s_kSetW65C02 | s_kSet6502 | s_kSet65SC02 | s_kSet65C02                },
    { "CPU_65CE02",       s_kSet65CE02 | s_kSet6502 | s_kSet65C02                               },
};



//  The instructions that 6502X has and 6502 does not. The mnemonics are the
//  ones of ca65.
static constexpr Ca65Processor::UndocumentedInstruction  s_kUndocumented[] =
{
    { "ALR", GlobalAddressingMode::Immediate,           0x4B },
    { "ANC", GlobalAddressingMode::Immediate,           0x0B },
    { "ANE", GlobalAddressingMode::Immediate,           0x8B },
    { "ARR", GlobalAddressingMode::Immediate,           0x6B },
    { "AXS", GlobalAddressingMode::Immediate,           0xCB },
    { "DCP", GlobalAddressingMode::ZeroPage,            0xC7 },
    { "DCP", GlobalAddressingMode::ZeroPageX,           0xD7 },
    { "DCP", GlobalAddressingMode::Absolute,            0xCF },
    { "DCP", GlobalAddressingMode::AbsoluteX,           0xDF },
    { "DCP", GlobalAddressingMode::AbsoluteY,           0xDB },
    { "DCP", GlobalAddressingMode::ZeroPageXIndirect,   0xC3 },
    { "DCP", GlobalAddressingMode::ZeroPageIndirectY,   0xD3 },
    { "ISC", GlobalAddressingMode::ZeroPage,            0xE7 },
    { "ISC", GlobalAddressingMode::ZeroPageX,           0xF7 },
    { "ISC", GlobalAddressingMode::Absolute,            0xEF },
    { "ISC", GlobalAddressingMode::AbsoluteX,           0xFF },
    { "ISC", GlobalAddressingMode::AbsoluteY,           0xFB },
    { "ISC", GlobalAddressingMode::ZeroPageXIndirect,   0xE3 },
    { "ISC", GlobalAddressingMode::ZeroPageIndirectY,   0xF3 },
    { "JAM", GlobalAddressingMode::SingleByteNoOperand, 0x02 },
    { "LAS", GlobalAddressingMode::AbsoluteY,           0xBB },
    { "LAX", GlobalAddressingMode::Immediate,           0xAB },
    { "LAX", GlobalAddressingMode::ZeroPage,            0xA7 },
    { "LAX", GlobalAddressingMode::ZeroPageY,           0xB7 },
    { "LAX", GlobalAddressingMode::Absolute,            0xAF },
    { "LAX", GlobalAddressingMode::AbsoluteY,           0xBF },
    { "LAX", GlobalAddressingMode::ZeroPageXIndirect,   0xA3 },
    { "LAX", GlobalAddressingMode::ZeroPageIndirectY,   0xB3 },
    { "NOP", GlobalAddressingMode::Immediate,           0x80 },
    { "NOP", GlobalAddressingMode::ZeroPage,            0x04 },
    { "NOP", GlobalAddressingMode::ZeroPageX,           0x14 },
    { "NOP", GlobalAddressingMode::Absolute,            0x0C },
    { "NOP", GlobalAddressingMode::AbsoluteX,           0x1C },
    { "RLA", GlobalAddressingMode::ZeroPage,            0x27 },
    { "RLA", GlobalAddressingMode::ZeroPageX,           0x37 },
    { "RLA", GlobalAddressingMode::Absolute,            0x2F },
    { "RLA", GlobalAddressingMode::AbsoluteX,           0x3F },
    { "RLA", GlobalAddressingMode::AbsoluteY,           0x3B },
    { "RLA", GlobalAddressingMode::ZeroPageXIndirect,   0x23 },
    { "RLA", GlobalAddressingMode::ZeroPageIndirectY,   0x33 },
    { "RRA", GlobalAddressingMode::ZeroPage,            0x67 },
    { "RRA", GlobalAddressingMode::ZeroPageX,           0x77 },
    { "RRA", GlobalAddressingMode::Absolute,            0x6F },
    { "RRA", GlobalAddressingMode::AbsoluteX,           0x7F },
    { "RRA", GlobalAddressingMode::AbsoluteY,           0x7B },
    { "RRA", GlobalAddressingMode::ZeroPageXIndirect,   0x63 },
    { "RRA", GlobalAddressingMode::ZeroPageIndirectY,   0x73 },
    { "SAX", GlobalAddressingMode::ZeroPage,            0x87 },
    { "SAX", GlobalAddressingMode::ZeroPageY,           0x97 },
    { "SAX", GlobalAddressingMode::Absolute,            0x8F },
    { "SAX", GlobalAddressingMode::ZeroPageXIndirect,   0x83 },
    { "SHA", GlobalAddressingMode::AbsoluteY,           0x9F },
    { "SHA", GlobalAddressingMode::ZeroPageIndirectY,   0x93 },
    { "SHX", GlobalAddressingMode::AbsoluteY,           0x9E },
    { "SHY", GlobalAddressingMode::AbsoluteX,           0x9C },
    { "SLO", GlobalAddressingMode::ZeroPage,            0x07 },
    { "SLO", GlobalAddressingMode::ZeroPageX,           0x17 },
    { "SLO", GlobalAddressingMode::Absolute,            0x0F },
    { "SLO", GlobalAddressingMode::AbsoluteX,           0x1F },
    { "SLO", GlobalAddressingMode::AbsoluteY,           0x1B },
    { "SLO", GlobalAddressingMode::ZeroPageXIndirect,   0x03 },
    { "SLO", GlobalAddressingMode::ZeroPageIndirectY,   0x13 },
    { "SRE", GlobalAddressingMode::ZeroPage,            0x47 },
    { "SRE", GlobalAddressingMode::ZeroPageX,           0x57 },
    { "SRE", GlobalAddressingMode::Absolute,            0x4F },
    { "SRE", GlobalAddressingMode::AbsoluteX,           0x5F },
    { "SRE", GlobalAddressingMode::AbsoluteY,           0x5B },
    { "SRE", GlobalAddressingMode::ZeroPageXIndirect,   0x43 },
    { "SRE", GlobalAddressingMode::ZeroPageIndirectY,   0x53 },
    { "TAS", GlobalAddressingMode::AbsoluteY,           0x9B },
};





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Processor::Ca65Processor
//
////////////////////////////////////////////////////////////////////////////////

Ca65Processor::Ca65Processor (const InstructionSetProvider & instructionSets) :
    m_instructionSets (instructionSets),
    m_undocumented    (instructionSets.GetBase())
{
    for (const UndocumentedInstruction & instruction : s_kUndocumented)
    {
        m_undocumented.Add (instruction.mnemonic, instruction.mode, instruction.opcode);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Processor::Select
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Processor::Select (Model model)
{
    m_model       = model;
    m_hasUsedCmos = m_hasUsedCmos || IsCmos();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Processor::TryPop
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Processor::TryPop()
{
    bool  hasSaved = !m_stack.empty();



    if (hasSaved)
    {
        Select (m_stack.back());
        m_stack.pop_back();
    }

    return hasSaved;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Processor::GetOpcodes
//
////////////////////////////////////////////////////////////////////////////////

const OpcodeTable & Ca65Processor::GetOpcodes() const
{
    const OpcodeTable  * opcodes = &m_instructionSets.GetBase();



    if (IsCmos())
    {
        opcodes = &m_instructionSets.GetExtended();
    }
    else if (m_model == Model::Nmos6502X)
    {
        opcodes = &m_undocumented;
    }

    return *opcodes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Processor::IsInstruction
//
//  Casso's table also has AS65's aliases for the flag instructions, which are
//  ordinary symbols in ca65. INA and DEA are ca65's aliases for INC A and
//  DEC A.
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Processor::IsInstruction (const std::string & name) const
{
    static const std::set<std::string>  s_kAs65Names = { "DISABLE", "ENABLE", "STC", "STI", "STD" };
    std::string  upper      = Utils::ToUpperCase (name);
    bool         isExcluded = s_kAs65Names.contains (upper) || (m_model == Model::Cmos65SC02 && IsBitInstruction (upper));
    bool         isAlias    = IsCmos() && (upper == "INA" || upper == "DEA");



    return isAlias || (!isExcluded && GetOpcodes().NamesAnInstruction (upper));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Processor::IsBitInstruction
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Processor::IsBitInstruction (const std::string & upperName)
{
    std::string  stem = upperName.substr (0, upperName.empty() ? 0 : upperName.size() - 1);



    return stem == "RMB" || stem == "SMB" || stem == "BBR" || stem == "BBS";
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Processor::GetInstructionSets
//
////////////////////////////////////////////////////////////////////////////////

int32_t Ca65Processor::GetInstructionSets() const
{
    int32_t  sets = s_kSet6502;



    if (m_model == Model::Nmos6502X)
    {
        sets |= s_kSet6502X;
    }

    if (IsCmos())
    {
        sets |= s_kSet65SC02;
    }

    if (m_model == Model::Cmos65C02)
    {
        sets |= s_kSet65C02;
    }

    return sets;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Processor::TryParse
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Processor::TryParse (const std::string & upperName, Model & model)
{
    bool  isKnown = true;



    if (upperName == "6502")
    {
        model = Model::Mos6502;
    }
    else if (upperName == "6502X")
    {
        model = Model::Nmos6502X;
    }
    else if (upperName == "65SC02")
    {
        model = Model::Cmos65SC02;
    }
    else if (upperName == "65C02")
    {
        model = Model::Cmos65C02;
    }
    else
    {
        isKnown = false;
    }

    return isKnown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Processor::GetConstants
//
////////////////////////////////////////////////////////////////////////////////

std::span<const Ca65Processor::Constant> Ca65Processor::GetConstants()
{
    return s_kConstants;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Processor::FindUndocumented
//
////////////////////////////////////////////////////////////////////////////////

const Ca65Processor::UndocumentedInstruction * Ca65Processor::FindUndocumented (Byte opcode)
{
    const UndocumentedInstruction  * found = nullptr;



    for (const UndocumentedInstruction & instruction : s_kUndocumented)
    {
        found = instruction.opcode == opcode ? &instruction : found;
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Processor::IsCmosCapability
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Processor::IsCmosCapability (const std::string & upperName, bool & isKnown)
{
    static const std::set<std::string>  s_kCmos =
    {
        "CPU_HAS_BITIMM", "CPU_HAS_BRA8", "CPU_HAS_INA", "CPU_HAS_PUSHXY", "CPU_HAS_STZ", "CPU_HAS_ZPIND",
    };



    isKnown = s_kCmos.contains (upperName);

    return isKnown;
}
