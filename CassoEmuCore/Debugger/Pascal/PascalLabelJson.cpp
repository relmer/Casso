#include "Pch.h"

#include "Debugger/Pascal/PascalLabelJson.h"

#include "Core/JsonValue.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelJson::Make
//
////////////////////////////////////////////////////////////////////////////////

JsonValue PascalLabelJson::Make (const PascalUserLabels::Map & labels)
{
    using Members = std::vector<std::pair<std::string, JsonValue>>;

    std::vector<JsonValue>  files;



    for (const auto & [hash, list] : labels)
    {
        std::vector<JsonValue>  entries;

        for (const UserLabel & label : list)
        {
            Members  members = { { "kind",      JsonValue (std::string (UserLabel::GetKindText (label.kind))) },
                                 { "segment",   JsonValue ((double) label.segment) },
                                 { "procedure", JsonValue ((double) label.procedure) } };

            if (label.kind != UserLabel::Kind::Procedure)
            {
                members.emplace_back ("offset", JsonValue ((double) label.offset));
            }

            if (label.kind == UserLabel::Kind::Field)
            {
                members.emplace_back ("path",  JsonValue (label.path));
                members.emplace_back ("field", JsonValue ((double) label.field));
            }

            for (const auto & [name, text] : { std::pair { "identifier", &label.identifier }, std::pair { "type", &label.type } })
            {
                if (!text->empty())
                {
                    members.emplace_back (name, JsonValue (*text));
                }
            }

            entries.push_back (JsonValue (std::move (members)));
        }

        files.push_back (JsonValue (Members { { "hash", JsonValue (hash) }, { "labels", JsonValue (std::move (entries)) } }));
    }

    return JsonValue (std::move (files));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelJson::Read
//
////////////////////////////////////////////////////////////////////////////////

PascalUserLabels::Map PascalLabelJson::Read (const JsonValue & list)
{
    PascalUserLabels  read;



    for (size_t i = 0; i < list.GetArraySize(); i++)
    {
        const JsonValue  & file   = list.GetArrayElement (i);
        const JsonValue  * labels = nullptr;
        std::string        hash;

        if (file.GetType() != JsonType::Object || !file.HasString ("hash", hash) || hash.empty() || !file.HasArray ("labels", labels))
        {
            continue;
        }

        for (size_t j = 0; j < labels->GetArraySize(); j++)
        {
            const JsonValue                & entry = labels->GetArrayElement (j);
            std::string                      kind;
            std::optional<UserLabel::Kind>   known;
            UserLabel                        label;
            bool                             isRead = entry.GetType() == JsonType::Object && entry.HasString ("kind", kind) && entry.HasInt ("segment", label.segment) && entry.HasInt ("procedure", label.procedure);

            known = UserLabel::FindKind (kind);

            if (!isRead || !known.has_value())
            {
                continue;
            }

            label.kind = *known;
            entry.HasInt    ("offset",     label.offset);
            entry.HasString ("path",       label.path);
            entry.HasInt    ("field",      label.field);
            entry.HasString ("identifier", label.identifier);
            entry.HasString ("type",       label.type);

            if ((!label.identifier.empty() || !label.type.empty()) && label.field >= 0)
            {
                read.Set (hash, label);
            }
        }
    }

    return read.GetAll();
}
