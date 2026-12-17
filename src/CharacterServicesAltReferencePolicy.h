#ifndef CHARACTER_SERVICES_ALT_REFERENCE_POLICY_H
#define CHARACTER_SERVICES_ALT_REFERENCE_POLICY_H

#include <algorithm>
#include <cstdint>
#include <optional>
#include <vector>

namespace CharacterServicesAltReference
{
// Pure policy only. The caller must obtain a fresh, authoritative IP snapshot;
// never construct verifiedCeiling from raw hidden quest markers alone.
enum class Mode : std::uint8_t { Automatic, Manual, Unlinked };

// An absent row is the default preference, NOT an authorized reference
// or quote. The caller must distinguish a successful left join from error.
struct StoredPreference
{
    Mode mode;
    std::uint32_t guid;
    std::uint64_t revision;
};

inline std::optional<StoredPreference> DecodePreference(std::uint32_t buyer,
    std::optional<std::uint8_t> mode, std::optional<std::uint32_t> guid,
    std::optional<std::uint64_t> revision)
{
    if (!buyer) return std::nullopt;
    if (!mode && !guid && !revision) return StoredPreference{Mode::Automatic,0,0};
    if (!mode || *mode > 2 || !revision || !*revision) return std::nullopt;
    auto const value=static_cast<Mode>(*mode);
    if (value == Mode::Manual)
    {
        if (!guid || !*guid || *guid == buyer) return std::nullopt;
    }
    else if (guid) return std::nullopt;
    return StoredPreference{value,guid.value_or(0),*revision};
}

struct Candidate
{
    std::uint32_t guid;
    std::uint32_t account;
    std::uint8_t verifiedCeiling;
    std::uint8_t effectiveStage;
    bool verifiedHuman;
    bool active;
};

struct Buyer
{
    std::uint32_t guid;
    std::uint32_t account;
    std::uint8_t rawStage;
    std::uint8_t serviceCap; // zero = no additional cap
    std::uint8_t realmCap;   // zero = no additional cap
};

struct Offer
{
    std::uint32_t guid;
    std::uint8_t eligibleStage;
    std::uint8_t target;
};

inline std::vector<Offer> Alternatives(Buyer const& buyer, std::vector<Candidate> const& candidates)
{
    std::vector<Offer> offers;
    if (!buyer.guid || !buyer.account || buyer.rawStage > 18)
        return offers;

    for (Candidate const& candidate : candidates)
    {
        if (!candidate.guid || candidate.guid == buyer.guid || candidate.account != buyer.account ||
            !candidate.verifiedHuman || !candidate.active)
            continue;

        // Reject ambiguous duplicate GUIDs, even if one row appears eligible.
        if (std::count_if(candidates.begin(), candidates.end(), [&](Candidate const& other)
            { return other.guid == candidate.guid; }) != 1)
            continue;

        if (candidate.verifiedCeiling > 18 || candidate.effectiveStage > 18)
            continue;

        auto eligible = std::min(candidate.verifiedCeiling, candidate.effectiveStage);
        auto target = std::min<std::uint8_t>(eligible, 7);
        if (buyer.serviceCap)
            target = std::min(target, buyer.serviceCap);
        if (buyer.realmCap)
            target = std::min(target, buyer.realmCap);
        // Reference identity remains valid even if catch-up is exhausted.
        // A lower-tier reference is not itself a purchase offer.
        offers.push_back({candidate.guid, eligible, target});
    }

    // Highest independently verified/effective progression first. Stable tie-break,
    // independent of database result order. No mutable progression side effects.
    std::sort(offers.begin(), offers.end(), [](Offer const& a, Offer const& b)
    {
        if (a.eligibleStage != b.eligibleStage)
            return a.eligibleStage > b.eligibleStage;
        return a.guid < b.guid;
    });
    return offers;
}

inline bool HasCatchUp(Buyer const& buyer, Offer const& reference)
{
    return buyer.rawStage < 7 && reference.target > buyer.rawStage &&
        reference.target <= 7;
}

inline std::optional<Offer> Resolve(Mode mode, std::uint32_t selectedGuid,
    std::vector<Offer> const& offers)
{
    if (mode == Mode::Automatic)
        return offers.empty() ? std::nullopt : std::optional<Offer>{offers.front()};
    if (mode != Mode::Manual || !selectedGuid)
        return std::nullopt;
    auto it = std::find_if(offers.begin(), offers.end(), [&](Offer const& offer)
        { return offer.guid == selectedGuid; });
    // Invalid manual selections fail closed; never silently replace them.
    return it == offers.end() ? std::nullopt : std::optional<Offer>{*it};
}
} // namespace CharacterServicesAltReference

#endif
