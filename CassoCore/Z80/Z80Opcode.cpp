#include "Pch.h"

#include "Z80/Z80Opcode.h"

#include "Z80/Z80Disassembler.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Opcode::Format
//
////////////////////////////////////////////////////////////////////////////////

std::string Z80Opcode::Format (const char * mark) const
{
    std::string  text;



    if (prefix > 0xFF)
    {
        text += std::format ("{}{:02X} ", mark, prefix >> 8);
    }

    if (prefix != 0)
    {
        text += std::format ("{}{:02X} ", mark, prefix & 0xFF);
    }

    return text + std::format ("{}{:02X}", mark, opcode);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Opcode::TryRead
//
////////////////////////////////////////////////////////////////////////////////

bool Z80Opcode::TryRead (std::span<const Byte> bytes, Z80Opcode & outOpcode)
{
    size_t  length    = Z80Disassembler::GetLength (bytes);
    bool    isIndexed = length > 1 && (bytes[0] == kDd || bytes[0] == kFd);



    outOpcode = {};

    if (length == 0)
    {
        return false;
    }

    if (isIndexed && bytes[1] == kCb)
    {
        outOpcode = { (Word) ((bytes[0] << 8) | kCb), bytes[length - 1] };
    }
    else if (isIndexed || bytes[0] == kCb || bytes[0] == kEd)
    {
        outOpcode = { bytes[0], bytes[1] };
    }
    else
    {
        outOpcode = { 0, bytes[0] };
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Opcode::TryParse
//
////////////////////////////////////////////////////////////////////////////////

bool Z80Opcode::TryParse (std::span<const Byte> values, std::vector<Z80Opcode> & outOpcodes, std::string & outError)
{
    outOpcodes.clear();

    for (size_t i = 0; i < values.size(); i++)
    {
        Z80Opcode  next;



        if ((values[i] == kDd || values[i] == kFd) && i + 1 < values.size())
        {
            next.prefix = values[i++];
        }

        if ((values[i] == kCb || (values[i] == kEd && next.prefix == 0)) && i + 1 < values.size())
        {
            next.prefix = (Word) ((next.prefix << 8) | values[i++]);
        }

        next.opcode = values[i];

        //  These are opcodes only after a CB or an ED.
        if ((next.prefix == 0 || next.prefix == kDd || next.prefix == kFd) &&
            (next.opcode == kCb || next.opcode == kDd || next.opcode == kEd || next.opcode == kFd))
        {
            outError = std::format ("{} needs an opcode after it.", next.Format());
            return false;
        }

        outOpcodes.push_back (next);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Opcode::Find
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Z80Opcode> Z80Opcode::Find (const std::string & mnemonic)
{
    static constexpr Word                 kPrefixes[] = { 0, kCb, kEd, kDd, kFd, (kDd << 8) | kCb, (kFd << 8) | kCb };
    std::vector<Z80Opcode>                documented;
    std::vector<Z80Opcode>                undocumented;
    Z80Instruction                        instruction;



    if (mnemonic == Z80Disassembler::kUndefinedMnemonic || mnemonic == Z80Disassembler::kNoOperationMnemonic)
    {
        return {};
    }

    for (Word prefix : kPrefixes)
    {
        for (int opcode = 0; opcode <= 0xFF; opcode++)
        {
            Z80Opcode          each  = { prefix, (Byte) opcode };
            Z80Opcode          found;
            std::vector<Byte>  bytes;



            if (prefix > 0xFF)
            {
                bytes = { (Byte) (prefix >> 8), kCb, 0 };
            }
            else if (prefix != 0)
            {
                bytes = { (Byte) prefix };
            }

            bytes.push_back (each.opcode);
            bytes.resize    (Z80Disassembler::kMaxInstructionBytes);

            //  A prefix byte in place of the opcode is some other instruction.
            if (!TryRead (bytes, found) || found != each || !Z80Disassembler::TryDecode (0, bytes, instruction) ||
                _stricmp (instruction.line.mnemonic.c_str(), mnemonic.c_str()) != 0)
            {
                continue;
            }

            (instruction.line.documented ? documented : undocumented).push_back (each);
        }
    }

    return documented.empty() ? undocumented : documented;
}
