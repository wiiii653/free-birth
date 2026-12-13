#include "Presets.h"
#include "project/AtomicFile.h"
#include <algorithm>
#include <fstream>
#include <set>
#include <stdexcept>
#include <utility>
#include <nlohmann/json.hpp>

namespace fb::midi {
namespace {
namespace fs = std::filesystem;
using Json = nlohmann::json;
constexpr size_t byteLimit = 16384;
void require(bool ok, const char* message = "Invalid MIDI routing library.") {
    if (!ok) throw std::runtime_error(message);
}

void validate(const RoutePreset& p) {
    require(p.tracks <= Output::all);
    require(p.offsetMs >= Routing::earliest && p.offsetMs <= Routing::latest);
    unsigned used = 0;
    for (int channel : p.channels) {
        require(channel >= 1 && channel <= 16);
        const auto bit = 1u << (channel-1);
        require(!(used & bit));
        used |= bit;
    }
}

void validate(const Presets& presets) {
    require(presets.size() <= presetLimit, "All 32 slots are full. Update or delete a preset first.");
    std::set<std::string> names;
    for (const auto& p : presets) {
        validate(p);
        constexpr auto nameError = "Use 1 to 24 characters without spaces at either end.";
        require(!p.name.empty() && p.name.size() <= 96 && p.name.front() != ' ' && p.name.back() != ' ',
                nameError);
        // Parsing checks UTF-8 on input. Also validate strings supplied by callers
        // using the same strict JSON encoder before counting code points.
        try {
            (void) Json(p.name).dump();
        } catch (const Json::exception&) {
            throw std::runtime_error("The preset name must be valid UTF-8.");
        }
        int count = 0;
        for (unsigned char c : p.name) {
            require(c >= 32 && c != 127, "The preset name contains a control character.");
            if ((c & 0xc0) != 0x80) ++count;
        }
        require(count <= 24,nameError);
        require(names.insert(p.name).second, "That name is already in use. Choose another or use Update.");
    }
}

int number(const Json& value, int low, int high) {
    require(value.is_number_integer());
    if (value.is_number_unsigned()) require(value.get<std::uint64_t>() <= std::uint64_t(high));
    const auto n = value.get<std::int64_t>();
    require(n >= low && n <= high);
    return int(n);
}
}

RoutePreset RoutePreset::capture(std::string name, const Routing& routing, unsigned selection) {
    RoutePreset result{std::move(name),{},selection & Output::all,routing.offsetMs()};
    for (int i = 0; i < 4; ++i) result.channels[i] = routing.channel(i);
    return result;
}

void RoutePreset::recall(Routing& routing, unsigned& selection) const {
    validate(*this);
    for (int i = 0; i < 4; ++i) routing.assign(i,channels[i]);
    routing.setOffset(offsetMs);
    selection = (selection & Output::clockBit) | tracks;
}

Presets loadPresets(const fs::path& file) {
    const auto status = fs::symlink_status(file);
    if (!fs::exists(status)) return {};
    require(fs::is_regular_file(status), "The MIDI preset library must be a regular file.");
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    require(in.is_open(), "Cannot open the MIDI preset library. Check file permissions.");
    const auto size = in.tellg();
    require(size > 0 && size <= std::streamoff(byteLimit));
    std::string bytes(size_t(size),'\0');
    in.seekg(0);
    require(bool(in.read(bytes.data(),std::streamsize(size))) && bytes.find('\0') == std::string::npos);
    Presets result;
    try {
        std::vector<std::set<std::string>> keys;
        const auto doc = Json::parse(bytes,[&](int depth, Json::parse_event_t event, Json& value) {
            require(depth <= 5);
            if (event == Json::parse_event_t::object_start) keys.emplace_back();
            if (event == Json::parse_event_t::object_end) keys.pop_back();
            if (event == Json::parse_event_t::key) require(keys.back().insert(value.get<std::string>()).second);
            return true;
        });
        require(doc.is_object() && doc.size() == 2 && doc.contains("version")
                && doc.at("version").is_number_integer() && doc.at("version") == 1,
                "Unsupported MIDI preset library version.");
        const auto& rows = doc.at("presets");
        require(rows.is_array() && rows.size() <= presetLimit);
        for (const auto& row : rows) {
            require(row.is_object() && row.size() == 4);
            const auto& map = row.at("channels");
            require(map.is_array() && map.size() == 4);
            RoutePreset p;
            p.name = row.at("name").get<std::string>();
            for (int i = 0; i < 4; ++i) p.channels[i] = number(map[i],1,16);
            p.tracks = unsigned(number(row.at("tracks"),0,Output::all));
            p.offsetMs = number(row.at("offsetMs"),Routing::earliest,Routing::latest);
            result.push_back(std::move(p));
        }
    } catch (const Json::exception&) {
        throw std::runtime_error("Cannot read MIDI routing presets. Check the file format.");
    }
    validate(result);
    return result;
}

namespace {
void checkPortable(const Presets&);
}

void savePresets(const fs::path& file, const Presets& expected, const Presets& next) {
    validate(next);
    Json rows = Json::array();
    for (const auto& p : next) {
        // Existing v1 names stay editable. Require portable names on add or rename.
        if (std::none_of(expected.begin(),expected.end(),[&](const auto& old) { return old.name == p.name; }))
            checkPortable({p});
        rows.push_back({{"name",p.name},{"channels",p.channels},{"tracks",p.tracks},{"offsetMs",p.offsetMs}});
    }
    const auto data = Json{{"version",1},{"presets",rows}}.dump();
    require(data.size() <= byteLimit);
    require(loadPresets(file) == expected, "Library changed. Reopen MIDI presets to refresh the list.");
    AtomicFile output(file);
    output.write(data.data(),data.size());
    output.commit(true);
}

namespace {
// Local v1 libraries predate exchange. Keep them readable, but refuse control
// characters and directional overrides in names crossing the file boundary.
void checkPortable(const Presets& rows) {
    require(!rows.empty(), "The file must contain at least one routing preset.");
    for (const auto& p : rows) {
        // Decoding is safe after the strict UTF-8 check in validate().
        for (size_t i = 0; i < p.name.size();) {
            const auto start = i;
            unsigned c = static_cast<unsigned char>(p.name[i++]);
            if (c >= 0xc0) {
                c &= c < 0xe0 ? 31 : c < 0xf0 ? 15 : 7;
                while (i < p.name.size() && (p.name[i] & 0xc0) == 0x80)
                    c = (c << 6) | (p.name[i++] & 63);
            }
            const bool space = c == 0xa0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200a)
                || c == 0x202f || c == 0x205f || c == 0x3000;
            require(!(space && (start == 0 || i == p.name.size())) && !(c >= 0x80 && c <= 0x9f)
                    && !(c >= 0x2028 && c <= 0x202e) && !(c >= 0x2066 && c <= 0x2069)
                    && c != 0xfeff && c != 0x200b && c != 0x061c && c != 0x2060
                    && c != 0x200e && c != 0x200f,
                    "A preset name contains unsupported spacing or control characters.");
        }
    }
}

std::string numbered(const std::string& name, int number) {
    const auto suffix = " (" + std::to_string(number) + ")";
    size_t end = 0, count = suffix.size();
    while (end < name.size() && count < 24) {
        ++count;
        ++end;
        while (end < name.size() && (name[end] & 0xc0) == 0x80) ++end;
    }
    return name.substr(0,end) + suffix;
}
}

PresetImport previewPresets(const fs::path& file, const Presets& local) {
    validate(local);
    auto incoming = loadPresets(file);
    checkPortable(incoming);
    PresetImport plan;
    // Reserve the entire file first so an alias cannot displace a later name.
    std::set<std::string> reserved;
    for (const auto& p : incoming) reserved.insert(p.name);
    for (auto& row : incoming) {
        const auto original = row.name;
        for (int n = 1; ; ++n) {
            if (n > 1) {
                row.name = numbered(original,n);
                if (reserved.contains(row.name)) continue;
            }
            const auto found = std::find_if(local.begin(),local.end(),
                [&](const auto& p) { return p.name == row.name; });
            if (found == local.end()) {
                reserved.insert(row.name);
                plan.renamed += n > 1;
                plan.additions.push_back(std::move(row));
                break;
            }
            if (*found == row) {
                reserved.insert(row.name);
                ++plan.skipped;
                break;
            }
        }
    }
    validate(plan.additions);
    // Never choose an arbitrary prefix when there is too little room.
    plan.selectAll(local.size() + plan.additions.size() <= presetLimit);
    return plan;
}

void PresetImport::selectAll(bool select) {
    included.reset();
    if (select)
        for (size_t i = 0; i < additions.size(); ++i) included.set(i);
}

Presets PresetImport::mergedWith(const Presets& local) const {
    require(included.any(), "Select at least one setup to import.");
    require(additions.size() <= presetLimit && local.size() <= presetLimit - included.count(),
            "Select fewer setups to fit the free slots.");
    auto next = local;
    for (size_t i = 0; i < additions.size(); ++i)
        if (included.test(i)) next.push_back(additions[i]);
    require(next.size() == local.size() + included.count(), "Invalid preset selection.");
    validate(next);
    return next;
}

void exportPresets(const fs::path& file, const Presets& rows, const Presets* previous) {
    require(file.extension() == ".fbroutes", "Use a .fbroutes file for routing exports.");
    validate(rows);
    checkPortable(rows);
    require(previous || !fs::exists(fs::symlink_status(file)),
            "File already exists. Choose another name or confirm replacement.");
    savePresets(file,previous ? *previous : Presets{},rows);
}
}
