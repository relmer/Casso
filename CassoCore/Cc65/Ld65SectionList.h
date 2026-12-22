#pragma once

struct Cc65Section;
struct Ld65Program;
class  Ld65Report;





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
    Ld65SectionList (Ld65Program & program, Ld65Report & report);

    //  Sections of one segment are in the order they are added.
    void  Add (size_t module, const Cc65Section & source, const std::string & segmentName);

private:
    void  JoinAlignment (size_t segment, uint32_t alignment, const std::string & title);

    static uint64_t  MeasureSection (const Cc65Section & section);

    Ld65Program  & m_program;
    Ld65Report   & m_report;
};
