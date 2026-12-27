#include "Pch.h"

#include "FileTypes/SaveSummary.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/FilePath.h"
#include "FileTypes/WizardryScenario.h"
#include "Machines/Apple2/Common/InfocomSave.h"
#include "Machines/Apple2/Common/IVolume.h"
#include "Machines/Apple2/Common/VolumeImage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SaveSummary::Find
//
////////////////////////////////////////////////////////////////////////////////

bool SaveSummary::Find (const std::vector<Byte> & sectors, std::vector<std::string> & outRows)
{
    std::vector<std::string>  lines;
    bool                      found = false;



    outRows.clear();

    if (FindInfocom (sectors, lines))
    {
        MakeRows ("Infocom saved games", lines, outRows);
        found = true;
    }
    else if (FindWizardry (sectors, lines))
    {
        MakeRows ("Wizardry saved game", lines, outRows);
        found = true;
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveSummary::MakeRows
//
////////////////////////////////////////////////////////////////////////////////

void SaveSummary::MakeRows (const std::string & heading, const std::vector<std::string> & lines, std::vector<std::string> & outRows)
{
    outRows.clear();

    Wrap (heading, outRows);
    outRows.push_back (std::string());

    for (const std::string & line : lines)
    {
        Wrap (line, outRows);
    }

    if (outRows.size() > kRows)
    {
        outRows.resize (kRows);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveSummary::FindInfocom
//
//  A disk with no file system Casso recognizes, whose positions have a
//  story's dynamic memory, each saved position a line.
//
////////////////////////////////////////////////////////////////////////////////

bool SaveSummary::FindInfocom (const std::vector<Byte> & sectors, std::vector<std::string> & outLines)
{
    std::vector<InfocomSave::Position>  positions;



    outLines.clear();

    if (VolumeImage::DetectFilesystem (sectors) != VolumeKind::Unknown)
    {
        return false;
    }

    InfocomSave::FindPositions (sectors, positions);

    for (const InfocomSave::Position & position : positions)
    {
        outLines.push_back (std::format ("{}. {}", position.number + 1, InfocomSave::Describe (position)));
    }

    return !outLines.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveSummary::FindWizardry
//
//  An Apple Pascal volume's SCENARIO.DATA decoded as the viewer decodes it:
//  a line for each record of the roster's table, from its cells. A scenario
//  with no characters is the line "No characters.", since its disk stops at
//  a monitor prompt or a missing-file message when booted.
//
////////////////////////////////////////////////////////////////////////////////

bool SaveSummary::FindWizardry (const std::vector<Byte> & sectors, std::vector<std::string> & outLines)
{
    HRESULT                   hr       = S_OK;
    std::unique_ptr<IVolume>  volume;
    FilePayload               payload;
    FileFacts                 facts;
    DecodeOptions             options;
    DecodedFile               file;
    std::wstring              error;
    bool                      isRoster = false;



    outLines.clear();

    BAIL_OUT_IF (VolumeImage::DetectFilesystem (sectors) != VolumeKind::Pascal, S_OK);

    volume = VolumeImage::CreateVolume (VolumeKind::Pascal, sectors);
    BAIL_OUT_IF (volume == nullptr, S_OK);

    hr = volume->Read (FilePath::Parse ("SCENARIO.DATA"), payload);
    BAIL_OUT_IF (FAILED (hr), S_OK);

    facts.volume = VolumeKind::Pascal;
    facts.name   = "SCENARIO.DATA";

    //  Only the roster is summarized, so the maze levels aren't drawn.
    options.levelMaps = false;

    hr = WizardryScenario::Decode (payload.bytes, facts, options, file, error);
    BAIL_OUT_IF (FAILED (hr), S_OK);

    for (const Paragraph & paragraph : file.paragraphs)
    {
        //  With no characters, the count is a line of text and not a title.
        if (paragraph.table == nullptr)
        {
            isRoster = isRoster || (!paragraph.runs.empty() && paragraph.runs[0].text.starts_with (L"Saved game: "));
            continue;
        }

        isRoster = true;

        //  The name in a column, then L and the level, as BART  L2 Human Samurai, Good.
        for (const RecordTable::Record & record : paragraph.table->records)
        {
            std::vector<std::string>  cells;

            for (const Run & cell : record.cells)
            {
                std::string  text;

                for (wchar_t ch : cell.text)
                {
                    text += (ch >= L' ' && ch < 0x7F) ? (char) ch : ' ';
                }

                cells.push_back (text);
            }

            if (cells.size() > kAlignmentCell)
            {
                outLines.push_back (std::format ("{:<{}}L{} {} {}, {}", cells[kNameCell], kNameColumn, cells[kLevelCell], cells[kRaceCell], cells[kClassCell], cells[kAlignmentCell]));
            }
        }
    }

    if (isRoster && outLines.empty())
    {
        outLines.push_back ("No characters.");
    }

Error:
    return isRoster && !outLines.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveSummary::Wrap
//
////////////////////////////////////////////////////////////////////////////////

void SaveSummary::Wrap (const std::string & line, std::vector<std::string> & ioRows)
{
    std::string  rest = line;



    while (rest.size() > kColumns)
    {
        size_t  space = rest.rfind (' ', kColumns);
        size_t  cut   = (space == std::string::npos || space == 0) ? kColumns : space;

        ioRows.push_back (rest.substr (0, cut));
        rest = rest.substr (rest[cut] == ' ' ? cut + 1 : cut);
    }

    ioRows.push_back (rest);
}
