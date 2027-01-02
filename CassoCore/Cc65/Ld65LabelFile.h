#pragma once

struct Ld65Program;
class  Ld65Evaluator;





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65LabelFile
//
//  The label file of cc65's ld65, for the VICE emulator's monitor. It has the
//  exports, then the labels of the modules with debug data.
//
////////////////////////////////////////////////////////////////////////////////

class Ld65LabelFile
{
public:
    Ld65LabelFile (Ld65Program & program, Ld65Evaluator & evaluator);

    std::string  Write ();

private:
    void         WriteLabel   (const std::string & name, int32_t value);
    std::string  DescribeExpr (size_t module, int32_t expr) const;

    static bool  IsLetter (char value);

    Ld65Program    & m_program;
    Ld65Evaluator  & m_evaluator;
    std::string      m_text;
};
