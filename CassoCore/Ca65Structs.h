#pragma once





struct Ca65Context;
class  Ca65Conditionals;
class  Ca65ExprParser;
class  Ca65Macros;
enum class Ca65Keyword;





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Structs
//
//  .struct, .union, and .enum blocks. A member is a constant: its offset, or
//  the next value of the .enum.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65Structs
{
public:
    Ca65Structs (Ca65Context & context, Ca65ExprParser & exprs, Ca65Macros & macros, Ca65Conditionals & conditionals);

    static bool  IsBlock   (Ca65Keyword directive);

    //  Starts after the directive.
    void  Run              (Ca65Keyword directive);

private:
    static constexpr int32_t  kMaxSize = 0xFFFFFF;

    int32_t  ReadStruct     (int32_t offset, bool isUnion);
    int32_t  ReadMember     (int32_t & offset);
    int32_t  ReadArray      (int32_t elementSize);
    int32_t  ReadTag        ();
    void     ReadEnum       ();
    bool     TryExpandMacro ();

    Ca65Context       & m_context;
    Ca65ExprParser    & m_exprs;
    Ca65Macros        & m_macros;
    Ca65Conditionals  & m_conditionals;
};
