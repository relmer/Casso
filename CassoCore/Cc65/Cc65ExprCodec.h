#pragma once

#include "Cc65/Cc65Object.h"





class Cc65ByteReader;
class Cc65ByteWriter;





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ExprCodec
//
//  Expressions in an object file: a node tag, then a literal, an import number
//  or a section number for a leaf, or the two operands for any other node. A
//  zero tag is a null operand.
//
////////////////////////////////////////////////////////////////////////////////

class Cc65ExprCodec
{
public:
    //  Returns the index of the root node in `object.exprs`, or kNone for a
    //  null expression. A tree that is too deep sets the reader's failure flag.
    static int32_t  Read  (Cc65ByteReader & reader, Cc65Object & object);
    static void     Write (Cc65ByteWriter & writer, const Cc65Object & object, int32_t expr);

    static bool  IsLeaf (Byte op) { return (op & Cc65Format::kExprTypeMask) == Cc65Format::kExprLeaf; }

private:
    static int32_t  ReadNode  (Cc65ByteReader & reader, Cc65Object & object, int depth);
    static void     WriteNode (Cc65ByteWriter & writer, const Cc65Object & object, int32_t expr, int32_t limit);
};
