#include "Pch.h"

#include "Debugger/Pascal/PascalRecordLayout.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalRecordLayout::FinishWord
//
////////////////////////////////////////////////////////////////////////////////

void PascalRecordLayout::FinishWord()
{
    constexpr int  kByte = PascalTypes::kCharBits;



    if (m_at.bit == 0)
    {
        return;
    }

    if (m_last != kNone)
    {
        PascalPart  & part = m_fields[m_last].part;



        if (part.bitOffset == 0)
        {
            part.bitWidth = 0;
        }
        else if (part.bitOffset <= kByte && part.bitWidth <= kByte)
        {
            part.bitOffset = kByte;
            part.bitWidth  = kByte;
        }
    }

    m_at.word++;
    m_at.bit = 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalRecordLayout::AddField
//
////////////////////////////////////////////////////////////////////////////////

void PascalRecordLayout::AddField (const std::string & identifier, int type, const std::string & variant)
{
    const PascalType  & of   = m_types.Get (type);
    int                 bits = m_isPacked ? of.bits : 0;
    PascalField         field;



    if (bits == 0 || m_at.bit + bits > PascalTypes::kWordBits)
    {
        FinishWord();
    }

    field.identifier     = identifier;
    field.variant        = variant;
    field.part.type      = type;
    field.part.offset    = m_at.word;
    field.part.bitOffset = m_at.bit;
    field.part.bitWidth  = bits;
    m_at.word           += (bits == 0) ? of.size : 0;
    m_at.bit            += bits;
    m_last               = (bits == 0) ? kNone : m_fields.size();
    m_fields.push_back (std::move (field));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalRecordLayout::AddFields
//
//  The fields are placed from the last, and are listed as the program has them.
//
////////////////////////////////////////////////////////////////////////////////

void PascalRecordLayout::AddFields (const std::vector<std::string> & identifiers, int type, const std::string & variant)
{
    size_t  first = m_fields.size();



    for (size_t i = identifiers.size(); i > 0; i--)
    {
        AddField (identifiers[i - 1], type, variant);
    }

    std::reverse (m_fields.begin() + (ptrdiff_t) first, m_fields.end());
    m_last = (m_last != kNone) ? first : kNone;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalRecordLayout::BeginVariants
//
////////////////////////////////////////////////////////////////////////////////

void PascalRecordLayout::BeginVariants()
{
    m_variants.push_back ({ m_at, GetSize() });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalRecordLayout::BeginVariant
//
////////////////////////////////////////////////////////////////////////////////

void PascalRecordLayout::BeginVariant()
{
    Variants  & variants = m_variants.back();



    variants.size = (std::max) (variants.size, GetSize());
    m_at          = variants.start;
    m_last        = kNone;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalRecordLayout::EndVariants
//
//  Nothing of a record comes after its variants.
//
////////////////////////////////////////////////////////////////////////////////

void PascalRecordLayout::EndVariants()
{
    m_at   = { (std::max) (m_variants.back().size, GetSize()), 0 };
    m_last = kNone;
    m_variants.pop_back();
}
