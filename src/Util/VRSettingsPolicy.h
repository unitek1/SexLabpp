#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <string_view>
#include <vector>

namespace VRSettingsPolicy
{
    // Keep added settings out of desktop P+ persistence. Original P+ VR keys
    // are not part of this filter and retain their upstream behavior.
    inline bool IsAddonSetting(std::string_view name)
    {
        return name == "bVRSuppressPLANCK" || name == "bVRSuppressHIGGSHands" ||
               name.starts_with("bVRPose") || name.starts_with("fVRPose") ||
               name.starts_with("iVRPose") || name.starts_with("bVRHead") ||
               name.starts_with("fVRHead") || name.starts_with("sVRAnimObject");
    }

    inline float Bounded(float value, float fallback, float minimum, float maximum)
    {
        return std::isfinite(value) ? std::clamp(value, minimum, maximum) : fallback;
    }

    // EditorIDs are identifiers, not file paths. Accept only identifier tokens;
    // reject malformed entries and deduplicate case-insensitively.
    inline std::vector<std::string> EditorIDs(std::string_view input)
    {
        std::vector<std::string> result;
        std::size_t start = 0;
        while (start < input.size()) {
            const auto end = input.find_first_of(",;\r\n", start);
            const auto token = input.substr(start, end == input.npos ? input.size() - start : end - start);
            const auto first = token.find_first_not_of(" \t");
            if (first != token.npos) {
                const auto last = token.find_last_not_of(" \t");
                std::string id(token.substr(first, last - first + 1));
                const bool valid = std::ranges::all_of(id, [](unsigned char c) { return std::isalnum(c) || c == '_'; });
                if (valid) {
                    std::ranges::transform(id, id.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                    if (std::ranges::find(result, id) == result.end())
                        result.push_back(std::move(id));
                }
            }
            if (end == input.npos)
                break;
            start = end + 1;
        }
        return result;
    }
}
