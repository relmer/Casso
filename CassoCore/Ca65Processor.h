#pragma once

#include "OpcodeTable.h"





class InstructionSetProvider;





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Processor
//
//  The processor .setcpu selects, and the instructions it has.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65Processor
{
public:
    enum class Model
    {
        Mos6502,
        Nmos6502X,      // the 6502 with its undocumented instructions
        Cmos65SC02,     // the 65C02 without RMB, SMB, BBR, and BBS
        Cmos65C02,
    };

    //  A constant ca65 defines before it reads the source, such as CPU_65C02.
    struct Constant
    {
        const char  * name;
        int32_t       value;
    };

    struct UndocumentedInstruction
    {
        const char                            * mnemonic;
        GlobalAddressingMode::AddressingMode    mode;
        Byte                                    opcode;
    };

    explicit Ca65Processor (const InstructionSetProvider & instructionSets);

    void   Select      (Model model);
    Model  GetModel    () const { return m_model; }
    bool   IsCmos      () const { return m_model == Model::Cmos65SC02 || m_model == Model::Cmos65C02; }
    bool   HasUsedCmos () const { return m_hasUsedCmos; }
    void   Push        () { m_stack.push_back (m_model); }
    bool   TryPop      ();

    const OpcodeTable  & GetOpcodes    () const;
    bool                 IsInstruction (const std::string & name) const;

    //  What .cpu returns: one bit for each instruction set the processor runs.
    int32_t              GetInstructionSets() const;

    static bool                       TryParse     (const std::string & upperName, Model & model);
    static std::span<const Constant>  GetConstants ();

    //  The 6502X instruction with this opcode, or null.
    static const UndocumentedInstruction *  FindUndocumented (Byte opcode);

    //  Whether every CMOS processor has the .cap capability. False in
    //  `isKnown` when ca65 has no such capability.
    static bool                       IsCmosCapability (const std::string & upperName, bool & isKnown);

private:
    static bool  IsBitInstruction (const std::string & upperName);

    const InstructionSetProvider  & m_instructionSets;
    OpcodeTable                     m_undocumented;
    Model                           m_model       = Model::Mos6502;
    std::vector<Model>              m_stack;
    bool                            m_hasUsedCmos = false;
};
