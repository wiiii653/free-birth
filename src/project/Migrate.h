#pragma once
#include <nlohmann/json.hpp>

namespace fb {
// Validate the document's own version and migrate it in place to schema 8.
// The documents are moved through the chain without copying.
nlohmann::json migrateProject(nlohmann::json document);
}
