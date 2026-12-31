#include "Pch.h"

#include "Cc65/Cc65ExprCodec.h"
#include "Cc65/Cc65ByteReader.h"
#include "Cc65/Cc65ByteWriter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ExprCodec::Read
//
////////////////////////////////////////////////////////////////////////////////

int32_t Cc65ExprCodec::Read (Cc65ByteReader & reader, Cc65Object & object)
{
    return ReadNode (reader, object, 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ExprCodec::ReadNode
//
//  An operand is added to the list before the node that has it, so an operand's
//  index is always lower than its node's.
//
////////////////////////////////////////////////////////////////////////////////

int32_t Cc65ExprCodec::ReadNode (Cc65ByteReader & reader, Cc65Object & object, int depth)
{
    Cc65ExprNode  node;
    int32_t       index = Cc65ExprNode::kNone;



    if (depth > Cc65Format::kMaxExprDepth)
    {
        reader.Fail();
    }

    node.op = reader.Read8();

    if (!reader.HasFailed() && node.op != Cc65Format::kExprNull)
    {
        if (node.op == Cc65Format::kExprLiteral)
        {
            node.value = (int32_t) reader.Read32();
        }
        else if (IsLeaf (node.op))
        {
            node.number = reader.ReadVar();
        }
        else
        {
            node.left  = ReadNode (reader, object, depth + 1);
            node.right = ReadNode (reader, object, depth + 1);
        }

        if (!reader.HasFailed())
        {
            index = object.AddExpr (node);
        }
    }

    return index;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ExprCodec::Write
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ExprCodec::Write (Cc65ByteWriter & writer, const Cc65Object & object, int32_t expr)
{
    WriteNode (writer, object, expr, (int32_t) object.exprs.size());
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ExprCodec::WriteNode
//
//  `limit` is the index of the node that has this operand. An operand at or
//  above it is written as null, so a list with a cycle cannot recurse forever.
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ExprCodec::WriteNode (Cc65ByteWriter & writer, const Cc65Object & object, int32_t expr, int32_t limit)
{
    bool                  isNull = expr < 0 || expr >= limit;
    const Cc65ExprNode  * node   = isNull ? nullptr : &object.exprs[(size_t) expr];



    if (isNull)
    {
        writer.Write8 (Cc65Format::kExprNull);
    }
    else
    {
        writer.Write8 (node->op);

        if (node->op == Cc65Format::kExprLiteral)
        {
            writer.Write32 ((uint32_t) node->value);
        }
        else if (IsLeaf (node->op))
        {
            writer.WriteVar (node->number);
        }
        else
        {
            WriteNode (writer, object, node->left,  expr);
            WriteNode (writer, object, node->right, expr);
        }
    }
}
