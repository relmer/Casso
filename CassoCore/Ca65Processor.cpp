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





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Processor::Ca65Processor
//
////////////////////////////////////////////////////////////////////////////////

Ca65Processor::Ca65Processor (const InstructionSetProvider & instructionSets) :
    m_instructionSets (instructionSets)
{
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
    return IsCmos() ? m_instructionSets.GetExtended() : m_instructionSets.GetBase();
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
