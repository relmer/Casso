#include "Pch.h"

#include "Debugger/Pascal/PCodeDialect.h"





//  Opcodes 128 to 215.
static constexpr PCodeOpcode  s_kApple2Opcodes[] =
{
    { "ABI",  PCodeOperand::None     },   // 128
    { "ABR",  PCodeOperand::None     },
    { "ADI",  PCodeOperand::None     },
    { "ADR",  PCodeOperand::None     },
    { "LAND", PCodeOperand::None     },
    { "DIF",  PCodeOperand::None     },
    { "DVI",  PCodeOperand::None     },
    { "DVR",  PCodeOperand::None     },
    { "CHK",  PCodeOperand::None     },   // 136
    { "FLO",  PCodeOperand::None     },
    { "FLT",  PCodeOperand::None     },
    { "INN",  PCodeOperand::None     },
    { "INT",  PCodeOperand::None     },
    { "LOR",  PCodeOperand::None     },
    { "MODI", PCodeOperand::None     },
    { "MPI",  PCodeOperand::None     },
    { "MPR",  PCodeOperand::None     },   // 144
    { "NGI",  PCodeOperand::None     },
    { "NGR",  PCodeOperand::None     },
    { "LNOT", PCodeOperand::None     },
    { "SRS",  PCodeOperand::None     },
    { "SBI",  PCodeOperand::None     },
    { "SBR",  PCodeOperand::None     },
    { "SGS",  PCodeOperand::None     },
    { "SQI",  PCodeOperand::None     },   // 152
    { "SQR",  PCodeOperand::None     },
    { "STO",  PCodeOperand::None     },
    { "IXS",  PCodeOperand::None     },
    { "UNI",  PCodeOperand::None     },
    { "LDE",  PCodeOperand::SegBig   },
    { "CSP",  PCodeOperand::Standard },
    { "LDCN", PCodeOperand::None     },
    { "ADJ",  PCodeOperand::UByte    },   // 160
    { "FJP",  PCodeOperand::Jump     },
    { "INC",  PCodeOperand::Big      },
    { "IND",  PCodeOperand::Big      },
    { "IXA",  PCodeOperand::Big      },
    { "LAO",  PCodeOperand::Big      },
    { "LSA",  PCodeOperand::Chars    },
    { "LAE",  PCodeOperand::SegBig   },
    { "MOV",  PCodeOperand::Big      },   // 168
    { "LDO",  PCodeOperand::Big      },
    { "SAS",  PCodeOperand::UByte    },
    { "SRO",  PCodeOperand::Big      },
    { "XJP",  PCodeOperand::Case     },
    { "RNP",  PCodeOperand::UByte    },
    { "CIP",  PCodeOperand::UByte    },
    { "EQU",  PCodeOperand::Compare  },
    { "GEQ",  PCodeOperand::Compare  },   // 176
    { "GRT",  PCodeOperand::Compare  },
    { "LDA",  PCodeOperand::LexBig   },
    { "LDC",  PCodeOperand::Constant },
    { "LEQ",  PCodeOperand::Compare  },
    { "LES",  PCodeOperand::Compare  },
    { "LOD",  PCodeOperand::LexBig   },
    { "NEQ",  PCodeOperand::Compare  },
    { "STR",  PCodeOperand::LexBig   },   // 184
    { "UJP",  PCodeOperand::Jump     },
    { "LDP",  PCodeOperand::None     },
    { "STP",  PCodeOperand::None     },
    { "LDM",  PCodeOperand::UByte    },
    { "STM",  PCodeOperand::UByte    },
    { "LDB",  PCodeOperand::None     },
    { "STB",  PCodeOperand::None     },
    { "IXP",  PCodeOperand::TwoBytes },   // 192
    { "RBP",  PCodeOperand::UByte    },
    { "CBP",  PCodeOperand::UByte    },
    { "EQUI", PCodeOperand::None     },
    { "GEQI", PCodeOperand::None     },
    { "GRTI", PCodeOperand::None     },
    { "LLA",  PCodeOperand::Big      },
    { "LDCI", PCodeOperand::Word     },
    { "LEQI", PCodeOperand::None     },   // 200
    { "LESI", PCodeOperand::None     },
    { "LDL",  PCodeOperand::Big      },
    { "NEQI", PCodeOperand::None     },
    { "STL",  PCodeOperand::Big      },
    { "CXP",  PCodeOperand::TwoBytes },
    { "CLP",  PCodeOperand::UByte    },
    { "CGP",  PCodeOperand::UByte    },
    { "LPA",  PCodeOperand::Chars    },   // 208
    { "STE",  PCodeOperand::SegBig   },
    { PCodeDialect::kpszUndefined, PCodeOperand::Undefined },
    { "EFJ",  PCodeOperand::Jump     },
    { "NFJ",  PCodeOperand::Jump     },
    { "BPT",  PCodeOperand::Big      },
    { "XIT",  PCodeOperand::None     },
    { "NOP",  PCodeOperand::None     },
};

static constexpr const char *  s_kApple2Standard[] =
{
    "IOC",    "NEW",    "MVL",    "MVR",    "EXIT",   "UREAD",  "UWRITE", "IDS",       // 0
    "TRS",    "TIM",    "FLC",    "SCN",    "USTAT",  nullptr,  nullptr,  nullptr,     // 8
    nullptr,  nullptr,  nullptr,  nullptr,  nullptr,  "LDSEG",  "RELSEG", "TRC",       // 16
    "RND",    "SIN",    "COS",    "LOG",    "ATAN",   "LN",     "EXP",    "SQRT",      // 24
    "MRK",    "RLS",    "IOR",    "UBUSY",  "POT",    "UWAIT",  "UCLEAR", "HLT",       // 32
    "MEMAV",                                                                           // 40
};

static constexpr const char *  s_kApple2Errors[] =
{
    "System error",
    "Value range error",
    "No procedure in segment-table",
    "Exit from uncalled procedure",
    "Stack overflow",
    "Integer overflow",
    "Divide by zero",
    "NIL pointer reference",
    "Program interrupted by user",
    "System I/O error",
    "I/O error",
    "Unimplemented instruction",
    "Floating point error",
    "String overflow",
    "Programmed HALT",
    "Programmed break-point",
    "Codespace overflow",
};





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeDialect::Get
//
////////////////////////////////////////////////////////////////////////////////

const PCodeDialect & PCodeDialect::Get (PCodeDialectId id)
{
    static const PCodeDialect  kApple2 (PCodeDialectId::Apple2, s_kApple2Opcodes, s_kApple2Standard, s_kApple2Errors);



    switch (id)
    {
        case PCodeDialectId::Apple2:
        default:
            return kApple2;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeDialect::GetOpcode
//
////////////////////////////////////////////////////////////////////////////////

const PCodeOpcode & PCodeDialect::GetOpcode (Byte opcode) const
{
    static constexpr PCodeOpcode  kUndefined = { kpszUndefined, PCodeOperand::Undefined };



    size_t  index = (size_t) opcode - kFirstOpcode;

    return (opcode >= kFirstOpcode && index < m_opcodes.size()) ? m_opcodes[index] : kUndefined;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeDialect::GetStandardProcedure
//
////////////////////////////////////////////////////////////////////////////////

const char * PCodeDialect::GetStandardProcedure (Byte number) const
{
    return (number < m_standard.size()) ? m_standard[number] : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeDialect::GetErrorText
//
////////////////////////////////////////////////////////////////////////////////

const char * PCodeDialect::GetErrorText (int number) const
{
    return (number >= 0 && (size_t) number < m_errors.size()) ? m_errors[number] : nullptr;
}
