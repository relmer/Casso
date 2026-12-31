#pragma once

class ElfImage;





////////////////////////////////////////////////////////////////////////////////
//
//  CRegister
//
//  A register a DWARF location can refer to. A 1-bit register is one bit of
//  A, X, Y, an RC register, or the status register P, at `bit`.
//
////////////////////////////////////////////////////////////////////////////////

enum class CRegisterKind
{
    Unmapped,
    A,
    X,
    Y,
    P,
    Rc,
    Rs,
};



struct CRegister
{
    CRegisterKind  kind  = CRegisterKind::Unmapped;
    uint32_t       index = 0;
    bool           isBit = false;
    uint32_t       bit   = 0;

    bool  IsMapped () const { return kind != CRegisterKind::Unmapped; }
};





////////////////////////////////////////////////////////////////////////////////
//
//  CRegisterMap
//
//  llvm-mos's DWARF register numbers (MOSRegisterInfo.td) to the 6502's
//  registers and the imaginary zero page registers. RC0 is at the `__rc0`
//  symbol; RCn follows at RC0 + n, and RSn is the RC pair 2n and 2n + 1.
//
////////////////////////////////////////////////////////////////////////////////

class CRegisterMap
{
public:
    static constexpr uint32_t  kDwarfA           = 0;
    static constexpr uint32_t  kDwarfX           = 1;
    static constexpr uint32_t  kDwarfY           = 2;
    static constexpr uint32_t  kDwarfP           = 3;
    static constexpr uint32_t  kDwarfLsbOffset   = 0x100;
    static constexpr uint32_t  kDwarfFlagC       = 0x200;
    static constexpr uint32_t  kDwarfFlagZ       = 0x201;
    static constexpr uint32_t  kDwarfFlagV       = 0x205;
    static constexpr uint32_t  kDwarfFlagN       = 0x206;
    static constexpr uint32_t  kDwarfRcBase      = 0x20000;
    static constexpr uint32_t  kDwarfRcLsbBase   = 0x21000;
    static constexpr uint32_t  kDwarfRsBase      = 0x30000;
    static constexpr uint32_t  kRcCount          = 256;
    static constexpr uint32_t  kRsCount          = kRcCount / 2;
    static constexpr uint32_t  kFlagBitC         = 0;
    static constexpr uint32_t  kFlagBitZ         = 1;
    static constexpr uint32_t  kFlagBitV         = 6;
    static constexpr uint32_t  kFlagBitN         = 7;
    static constexpr Word      kDefaultRc0       = 0;
    static constexpr uint32_t  kNamedRcCount     = 32;
    static constexpr uint32_t  kNamedRsCount     = kNamedRcCount / 2;

    static CRegister  GetRegister (uint32_t dwarfNumber);
    static uint32_t   GetSize     (const CRegister & reg);

    //  The register's name: A, X, Y, P, RC3, RS2, and RC3.1 for a bit.
    static std::string  GetName   (const CRegister & reg);

    //  The register an upper-case name specifies: RC0 to RC31, or RS0 to RS15.
    //  Returns false for any other text.
    static bool       TryParseName (std::string_view name, CRegister & reg);

    //  RC0's address from the `__rc0` symbol. Returns false, and sets RC0
    //  to $00, for an image without the symbol.
    bool  TrySetRc0FromElf (const ElfImage & elf);
    void  SetRc0           (Word address) { m_rc0 = address; }
    Word  GetRc0           () const       { return m_rc0; }

    //  The zero page address of an RC or RS register. Returns false for a
    //  hardware register.
    bool  TryGetAddress (const CRegister & reg, Word & address) const;

private:
    Word  m_rc0 = kDefaultRc0;
};
