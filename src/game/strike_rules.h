// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <optional>

// The timed game uses the individual terms as it receives each input.
// With known inputs we can also evaluate the complete formulas directly.
// An empty result means the original division would restart the game.
namespace psii::strike {
using Amount=std::uint16_t;

// Divide this score by agility. A ratio of 256 means equal stats.
constexpr Amount dexterity_score(Amount dexterity) {
    return Amount(dexterity*256u);
}
struct Band {
    Amount minimum_ratio;
    Amount last_hit;
};
inline constexpr Band low{0,204}, normal{128,229}, high{384,255};

constexpr Amount penalized(Amount limit) {return limit/2;}
constexpr Amount hit_roll(std::uint32_t draw) {return draw%256;}

// A refused technique skips the draw. For a real roll an exact tie succeeds.
constexpr bool within_limit(Amount roll,Amount limit) {return roll<=limit;}

constexpr std::optional<Amount> accuracy(Amount dexterity,Amount agility,bool penalty) {
    if(!agility) return std::nullopt;
    const auto ratio=dexterity_score(dexterity)/agility;
    const auto band=ratio<normal.minimum_ratio ? low : ratio<high.minimum_ratio ? normal : high;
    return penalty ? penalized(band.last_hit) : band.last_hit;
}

// First form (attack + 84 + variation) * 256, with the addition wrapping
// before scaling. The defense divisor also wraps at 16 bits.
constexpr Amount variation(std::uint32_t draw) {return draw%32;}
inline constexpr Amount attack_bonus=84, defense_weight=5, defense_base=100;
constexpr std::uint32_t scaled_attack(std::uint32_t total) {return total*256u;}

// The equipped bit is outside the seven-bit item number. Weapon power
// contributes a factor of power + 2. Only the low word of the product
// contributes to lost life.
constexpr Amount weapon_number(Amount item) {return item&127;}
inline constexpr Amount power_bonus=2;
constexpr Amount life_loss(std::uint32_t product) {return Amount(product)/256;}

constexpr std::optional<Amount> physical_damage(Amount attack,Amount defense,
                                                std::uint8_t weapon_power,std::uint32_t draw) {
    const auto strength=Amount(attack+attack_bonus+variation(draw));
    const auto numerator=scaled_attack(strength);
    const auto divisor=Amount(defense_weight*defense+defense_base);
    if(!divisor) return std::nullopt;
    const auto quotient=numerator/divisor;
    // If the quotient will not fit, the original leaves the numerator
    // in place. The weapon multiplier uses only its low word.
    const Amount base=Amount(quotient>65535 ? numerator : quotient);
    return life_loss(base*(weapon_power+power_bonus));
}

// One draw picks a whole percentage, including both endpoints.
struct TechniqueScale {
    Amount minimum, maximum;
    static constexpr Amount hundred_percent=100;

    constexpr Amount bonus(std::uint32_t draw) const {
        return draw%(maximum-minimum+1u);
    }
    constexpr Amount damage(Amount power,std::uint32_t draw) const {
        const auto percent=minimum+bonus(draw);
        const auto product=std::uint32_t(power)*percent;
        const auto loss=product/hundred_percent;
        // On quotient overflow the subtraction sees the product's low word.
        return Amount(loss>65535 ? product : loss);
    }
};
inline constexpr TechniqueScale wide{84,115}, steady{92,107};
} // namespace psii::strike
