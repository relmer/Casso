#include "Pch.h"

#include "Debugger/Basic/BasicReferenceText.h"
#include "Debugger/Basic/ApplesoftProgram.h"
#include "Debugger/Basic/BasicProgramFactory.h"
#include "Debugger/Basic/BusinessBasicProgram.h"

#include "ApplesoftTokenizer.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BasicReferenceText::BasicReferenceText
//
////////////////////////////////////////////////////////////////////////////////

BasicReferenceText::BasicReferenceText (const std::string & text, const ReadValue * readValue, bool hasLongNames) :
    m_readValue    (readValue),
    m_hasLongNames (hasLongNames)
{
    std::ranges::copy_if   (text, std::back_inserter (m_text), [] (char ch) { return ch != ' '; });
    std::ranges::transform (m_text, m_text.begin(), [] (char ch) { return (char) std::toupper ((unsigned char) ch); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicReferenceText::IsReference
//
////////////////////////////////////////////////////////////////////////////////

bool BasicReferenceText::IsReference (const std::string & text, bool hasLongNames)
{
    BasicReferenceText  reader (text, nullptr, hasLongNames);
    BasicReference      reference;



    return BasicProgramFactory::TryParseReference (text, reference) ||
           (reader.TryReadReference (reference, false) && reader.m_at == reader.m_text.size());
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicReferenceText::TryResolve
//
////////////////////////////////////////////////////////////////////////////////

bool BasicReferenceText::TryResolve (const std::string & text, const ReadValue & readValue, BasicReference & reference, bool hasLongNames)
{
    BasicReferenceText  reader    (text, &readValue, hasLongNames);
    bool                isLiteral = hasLongNames ? BusinessBasicProgram::TryParseReference (reader.m_text, reference)
                                                 : ApplesoftProgram::TryParseReference (text, reference);



    return isLiteral ||
           (reader.TryReadReference (reference, false) && reader.m_at == reader.m_text.size());
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicReferenceText::TryReadReference
//
//  A name, its type's sign, and any subscripts, each truncated to a whole
//  number as Applesoft truncates it. The reference's name is as the
//  interpreter's IBasicProgram has it: two characters and the sign for
//  Applesoft, and the whole name alone for Business BASIC.
//
////////////////////////////////////////////////////////////////////////////////

bool BasicReferenceText::TryReadReference (BasicReference & reference, bool isSubscript)
{
    std::string            name;
    std::optional<double>  value;



    reference = BasicReference();

    if (m_at >= m_text.size() || !std::isupper ((unsigned char) m_text[m_at]))
    {
        return false;
    }

    while (m_at < m_text.size() && (std::isalnum ((unsigned char) m_text[m_at]) || (m_hasLongNames && IsAt ('.'))))
    {
        name += m_text[m_at++];
    }

    reference.name = m_hasLongNames ? name : name.substr (0, 2);

    if (IsAt ('%') || IsAt ('$') || (m_hasLongNames && IsAt ('&')))
    {
        reference.type  = IsAt ('%') ? BasicType::Integer : IsAt ('$') ? BasicType::String : BasicType::LongInteger;
        reference.name += m_hasLongNames ? std::string() : m_text.substr (m_at, 1);
        name           += m_text[m_at++];
    }

    //  Applesoft finds a keyword anywhere in a name.
    if ((isSubscript && !m_hasLongNames) ? HasKeyword (name) : IsFunction (name))
    {
        return false;
    }

    if (!IsAt ('('))
    {
        return true;
    }

    do
    {
        m_at++;
        value = ReadSum();

        if (!value.has_value())
        {
            return false;
        }

        value = std::floor (*value);

        if (m_readValue != nullptr && (*value < 0 || *value > kMaxSubscript))
        {
            return false;
        }

        reference.subscripts.push_back (m_readValue != nullptr ? (int) *value : 0);
    }
    while (IsAt (','));

    if (!IsAt (')'))
    {
        return false;
    }

    m_at++;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicReferenceText::ReadSum
//
////////////////////////////////////////////////////////////////////////////////

std::optional<double> BasicReferenceText::ReadSum()
{
    std::optional<double>  value = ReadProduct();



    while (value.has_value() && (IsAt ('+') || IsAt ('-')))
    {
        bool                   isAdd = m_text[m_at++] == '+';
        std::optional<double>  right = ReadProduct();



        value = right.has_value() ? std::optional<double> (isAdd ? *value + *right : *value - *right) : std::nullopt;
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicReferenceText::ReadProduct
//
//  A divisor of zero has no value, except while only the text is checked,
//  when every variable reads as zero.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<double> BasicReferenceText::ReadProduct()
{
    std::optional<double>  value = ReadFactor();



    while (value.has_value() && (IsAt ('*') || IsAt ('/')))
    {
        bool                   isMultiply = m_text[m_at++] == '*';
        std::optional<double>  right      = ReadFactor();



        if (!right.has_value() || (!isMultiply && *right == 0 && m_readValue != nullptr))
        {
            return std::nullopt;
        }

        value = isMultiply ? *value * *right : (*right == 0) ? 0 : *value / *right;
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicReferenceText::ReadFactor
//
////////////////////////////////////////////////////////////////////////////////

std::optional<double> BasicReferenceText::ReadFactor()
{
    std::optional<double>  value;



    if (m_at >= m_text.size() || m_depth >= kMaxDepth)
    {
        return std::nullopt;
    }

    m_depth++;

    if (IsAt ('-') || IsAt ('+'))
    {
        bool  isNegative = m_text[m_at++] == '-';



        value = ReadFactor();
        value = (value.has_value() && isNegative) ? std::optional<double> (-*value) : value;
    }
    else if (IsAt ('('))
    {
        m_at++;
        value = ReadSum();
        value = IsAt (')') ? value : std::nullopt;
        m_at++;
    }
    else
    {
        value = std::isupper ((unsigned char) m_text[m_at]) ? ReadVariable() : ReadNumber();
    }

    m_depth--;
    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicReferenceText::ReadNumber
//
////////////////////////////////////////////////////////////////////////////////

std::optional<double> BasicReferenceText::ReadNumber()
{
    double                  value  = 0;
    const char            * first  = m_text.data() + m_at;
    std::from_chars_result  result = std::from_chars (first, m_text.data() + m_text.size(), value);



    if (result.ec != std::errc())
    {
        return std::nullopt;
    }

    m_at += (size_t) (result.ptr - first);
    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicReferenceText::ReadVariable
//
//  A string is a type mismatch as a subscript.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<double> BasicReferenceText::ReadVariable()
{
    BasicReference              reference;
    std::optional<std::string>  text;
    double                      value     = 0;



    if (!TryReadReference (reference, true) || reference.type == BasicType::String)
    {
        return std::nullopt;
    }

    if (m_readValue == nullptr)
    {
        return 0;
    }

    text = (*m_readValue) (reference);

    if (!text.has_value() || std::from_chars (text->data(), text->data() + text->size(), value).ec != std::errc())
    {
        return std::nullopt;
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicReferenceText::IsFunction
//
//  A keyword that is a whole name, such as PEEK or STR$, with its parenthesis
//  or without, or FN with a function's name after it.
//
////////////////////////////////////////////////////////////////////////////////

bool BasicReferenceText::IsFunction (const std::string & name)
{
    for (int token = ApplesoftTokenizer::kFirstToken; token <= ApplesoftTokenizer::kLastToken; token++)
    {
        std::string  keyword = ApplesoftTokenizer::GetKeyword ((Byte) token);



        if (name == keyword || name + "(" == keyword)
        {
            return true;
        }
    }

    return name.starts_with ("FN");
}





////////////////////////////////////////////////////////////////////////////////
//
//  BasicReferenceText::HasKeyword
//
////////////////////////////////////////////////////////////////////////////////

bool BasicReferenceText::HasKeyword (const std::string & name)
{
    for (int token = ApplesoftTokenizer::kFirstToken; token <= ApplesoftTokenizer::kLastToken; token++)
    {
        std::string  keyword = ApplesoftTokenizer::GetKeyword ((Byte) token);



        if ((name + "(").find (keyword) != std::string::npos)
        {
            return true;
        }
    }

    return false;
}
