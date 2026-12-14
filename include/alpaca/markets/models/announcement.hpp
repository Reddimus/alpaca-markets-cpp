#pragma once

#include <alpaca/markets/models/status.hpp>

#include <string>
#include <vector>

namespace alpaca::markets {

/// Corporate action announcement categories.
enum class AnnouncementType {
    Dividend,  ///< Cash or stock dividend.
    Merger,    ///< Corporate merger.
    Spinoff,   ///< Corporate spinoff.
    Split,     ///< Forward or reverse stock split.
};

/// Convert an AnnouncementType to its API query string.
std::string announcementTypeToString(AnnouncementType type);

/// Date field used to filter corporate action announcements.
enum class AnnouncementDateType {
    DeclarationDate,  ///< Declaration date.
    RecordDate,       ///< Shareholder record date.
    ExDate,           ///< Ex-dividend / ex-split date.
    PayableDate,      ///< Payable date.
};

/// Convert an AnnouncementDateType to its API query string.
std::string announcementDateTypeToString(AnnouncementDateType type);

/// Trading API corporate action announcement record.
class Announcement {
public:
    /// Deserialize a JSON object into this Announcement.
    Status fromJSON(const std::string& json);

    std::string id;                         ///< Announcement UUID.
    std::string corporate_actions_id;       ///< Corporate action identifier.
    std::string ca_type;                    ///< Primary corporate action type.
    std::string ca_sub_type;                ///< Corporate action subtype.
    std::string initiating_symbol;          ///< Initiating ticker symbol.
    std::string initiating_original_cusip;  ///< Initiating security CUSIP.
    std::string target_symbol;              ///< Target ticker symbol.
    std::string target_original_cusip;      ///< Target security CUSIP.
    std::string declaration_date;           ///< Declaration date (`YYYY-MM-DD`).
    std::string expiration_date;            ///< Expiration date (`YYYY-MM-DD`).
    std::string record_date;                ///< Record date (`YYYY-MM-DD`).
    std::string payable_date;               ///< Payable date (`YYYY-MM-DD`).
    std::string cash;                       ///< Cash amount string.
    std::string old_rate;                   ///< Old share ratio string.
    std::string new_rate;                   ///< New share ratio string.
};

}  // namespace alpaca::markets
