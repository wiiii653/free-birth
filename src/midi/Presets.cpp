#include "Presets.h"
#include "project/AtomicFile.h"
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
        throw std::runtime_error("Cannot read MIDI routing presets. Check the library and its .bak file.");
    }
    validate(result);
    return result;
}

void savePresets(const fs::path& file, const Presets& expected, const Presets& next) {
    validate(next);
    Json rows = Json::array();
    for (const auto& p : next)
        rows.push_back({{"name",p.name},{"channels",p.channels},{"tracks",p.tracks},{"offsetMs",p.offsetMs}});
    const auto data = Json{{"version",1},{"presets",rows}}.dump();
    require(data.size() <= byteLimit);
    require(loadPresets(file) == expected, "Library changed. Reopen MIDI presets to refresh the list.");
    AtomicFile output(file);
    output.write(data.data(),data.size());
    output.commit(true);
}
}
