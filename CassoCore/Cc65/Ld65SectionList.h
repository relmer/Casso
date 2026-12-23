#pragma once

struct Cc65Section;
struct Ld65Program;
class  Ld65Report;
struct Ld65LinkInput;





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65SectionList
//
//  Joins the sections of the modules into segments.
//
////////////////////////////////////////////////////////////////////////////////

class Ld65SectionList
{
public:
    Ld65SectionList (Ld65Program & program, const Ld65LinkInput & input, Ld65Report & report);

    //  Sections of one segment are in the order they are added.
    void  Add (size_t module, const Cc65Section & source, const std::string & segmentName);

private:
    void  JoinAlignment (size_t segment, uint32_t alignment, const std::string & title);

    static uint64_t  MeasureSection (const Cc65Section & section);

    Ld65Program          & m_program;
    const Ld65LinkInput  & m_input;
    Ld65Report           & m_report;
};
