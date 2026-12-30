#include "Pch.h"

#include "Debugger/Pascal/PCodeCalleeTable.h"

#include "Debugger/Pascal/PascalCodeImage.h"





static constexpr PCodeSystemCall  s_kSystemCalls[] =
{
    {  0,  3, "FINIT",        { 3, 0 } },
    {  0,  4, "FRESET",       { 1, 0 } },
    {  0,  5, "FOPEN",        { 4, 0 } },
    {  0,  6, "FCLOSE",       { 2, 0 } },
    {  0,  7, "FGET",         { 1, 0 } },
    {  0,  8, "FPUT",         { 1, 0 } },
    {  0, 10, "FEOF",         { 3, 1 } },
    {  0, 11, "FEOLN",        { 3, 1 } },
    {  0, 12, "FREADINT",     { 2, 0 } },
    {  0, 13, "FWRITEINT",    { 3, 0 } },
    {  0, 16, "FREADCHAR",    { 2, 0 } },
    {  0, 17, "FWRITECHAR",   { 3, 0 } },
    {  0, 18, "FREADSTRING",  { 3, 0 } },
    {  0, 19, "FWRITESTRING", { 3, 0 } },
    {  0, 20, "FWRITEBYTES",  { 4, 0 } },
    {  0, 21, "FREADLN",      { 1, 0 } },
    {  0, 22, "FWRITELN",     { 1, 0 } },
    {  0, 23, "SCONCAT",      { 3, 0 } },
    {  0, 24, "SINSERT",      { 4, 0 } },
    {  0, 25, "SCOPY",        { 4, 0 } },
    {  0, 26, "SDELETE",      { 3, 0 } },
    {  0, 27, "SPOS",         { 4, 1 } },
    {  0, 28, "FBLOCKIO",     { 8, 1 } },
    {  0, 29, "FGOTOXY",      { 2, 0 } },
    { 30,  2, "FREADDEC",     { 3, 0 } },
    { 30,  3, "FWRITEDEC",    { 12, 0 } },
    { 31,  2, "FSEEK",        { 2, 0 } },
    { 31,  3, "FREADREAL",    { 2, 0 } },
    { 31,  4, "FWRITEREAL",   { 5, 0 } },
};





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeSystemCall::Find
//
////////////////////////////////////////////////////////////////////////////////

const PCodeSystemCall * PCodeSystemCall::Find (int segment, int procedure)
{
    const PCodeSystemCall  * found = std::ranges::find_if (s_kSystemCalls, [=] (const PCodeSystemCall & call) { return call.segment == segment && call.procedure == procedure; });



    return (found != std::end (s_kSystemCalls)) ? found : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeCalleeTable::AddSegment
//
//  A procedure's return has the count of its result's words.
//
////////////////////////////////////////////////////////////////////////////////

void PCodeCalleeTable::AddSegment (const PascalCodeSegment & segment)
{
    std::vector<PCodeLine>  lines;



    for (const PascalCodeProcedure & procedure : segment.procedures)
    {
        PCodeCallee        callee;
        const PCodeLine  * last   = nullptr;



        if (!procedure.isPresent || procedure.isAssembly || procedure.isDamaged)
        {
            continue;
        }

        segment.GetInstructions (procedure.number, lines);
        callee.parameterWords = procedure.parameterBytes / 2;

        last                  = segment.FindReturn (procedure.number, lines);
        callee.resultWords    = (last != nullptr) ? last->first : 0;

        m_callees[{ segment.number, procedure.number }] = callee;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeCalleeTable::Find
//
////////////////////////////////////////////////////////////////////////////////

std::optional<PCodeCallee> PCodeCalleeTable::Find (int segment, int procedure) const
{
    auto                     found  = m_callees.find ({ segment, procedure });
    const PCodeSystemCall  * system = PCodeSystemCall::Find (segment, procedure);



    if (found != m_callees.end())
    {
        return found->second;
    }

    return (system != nullptr) ? std::optional<PCodeCallee> (system->callee) : std::nullopt;
}
