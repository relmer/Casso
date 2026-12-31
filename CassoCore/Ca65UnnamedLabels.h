#pragma once

#include "Ca65Expr.h"
#include "Ca65SourceLines.h"





class Ca65Diagnostics;





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65UnnamedLabels
//
//  Labels written as a colon alone, in source order. :- is the last one before
//  the reference and :+ is the next one after it.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65UnnamedLabels
{
public:
    void           Define     (const Ca65Expr::Ptr & address, const Ca65Position & position);

    //  Null for a reference to a label before the first one.
    Ca65Expr::Ptr  Reference  (int distance, const Ca65Position & position);

    //  Reports the forward references that have no label, and warns about the
    //  labels that have no reference.
    void           Finish     (Ca65Diagnostics & diagnostics);

    //  Null until the label has been read.
    Ca65Expr::Ptr  Resolve    (int index) const;

private:
    struct Label
    {
        Ca65Expr::Ptr  address;
        Ca65Position   position;                // of the label, or of the first reference before it
        bool           isReferenced = false;
    };

    std::vector<Label>  m_labels;
    size_t              m_definedCount = 0;
    bool                m_isFinished   = false;
};
