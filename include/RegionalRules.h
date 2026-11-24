#pragma once
#include "FreePlay.h"
namespace ttcg {
inline const RegionalCulture& regionalCulture(const CollectionSave& s, unsigned hold) {
    static const RegionalCulture empty{};
    auto it = s.culture.regions.find(hold);
    return it == s.culture.regions.end() ? empty : it->second;
}
inline unsigned regionalRandom(unsigned& state) {
    state = invitationHash(state + 0x9E3779B9u);
    if (!state) state = 0x54544347u;
    return state;
}
inline unsigned nextRegionalChange(unsigned hour, unsigned& random, bool trade = false) {
    const unsigned minimum = trade ? regionalTradeProtectionHours : regionalRuleProtectionHours;
    const unsigned maximum = (trade ? 45 : 21) * 24;
    return std::min(hour + minimum + regionalRandom(random) % (maximum - minimum + 1), regionalClockLimit);
}
// How often drift settles on each trade rule, One to All. A hold never drifts to
// the rule it already has, so these weights give shares of time near 35, 30, 25
// and 10 in a hundred; All is the rare one.
inline constexpr std::array<unsigned, 4> tradeDriftWeights{42, 29, 22, 7};
inline unsigned driftedTrade(const std::vector<unsigned>& choices, unsigned& random) {
    unsigned total = 0;
    for (auto trade : choices) total += tradeDriftWeights[trade - TradeOne];
    if (!total) return 0;
    auto pick = regionalRandom(random) % total;
    for (auto trade : choices) {
        const auto weight = tradeDriftWeights[trade - TradeOne];
        if (pick < weight) return trade;
        pick -= weight;
    }
    return choices.back();
}
// One step of drift: a rule arrives or leaves. `additions` and `removals` are the
// rules allowed to. No forbidden presets or rule-count cap: drift favors two to four rules.
inline unsigned driftedRules(unsigned current, unsigned additions, unsigned removals, unsigned& random) {
    const auto count = std::popcount(current);
    const unsigned addChance = count < 2 ? 85 : count < 4 ? 60 : count == 4 ? 30 : 10;
    const bool add = additions && (!removals || regionalRandom(random) % 100 < addChance);
    const auto choices = add ? additions : removals;
    if (!choices) return current;
    const bool hidden = !(current & (Open | ThreeOpen));
    auto weight = [&](unsigned bit) -> unsigned {
        if (add) return hidden ? (bit == Open ? 5u : bit == ThreeOpen ? 4u : 1u) : 1u;
        return (bit == Open || bit == ThreeOpen) ? 1u : 2u;
    };
    unsigned total = 0;
    for (auto bit : ruleFlags)
        if (choices & bit) total += weight(bit);
    if (!total) return current;
    auto pick = regionalRandom(random) % total;
    for (auto bit : ruleFlags)
        if (choices & bit) {
            const auto w = weight(bit);
            if (pick < w) return add ? withSpreadRule(current, bit) : withoutCultureRule(current, bit);
            pick -= w;
        }
    return current;
}
// Rules that can be added to a set, or dropped from it, leaving a legal one.
inline unsigned legalAdditions(unsigned rules) {
    unsigned result = 0;
    for (auto bit : ruleFlags)
        if (!(rules & bit) && validRules(withSpreadRule(rules, bit))) result |= bit;
    return result;
}
inline unsigned legalRemovals(unsigned rules) {
    unsigned result = 0;
    for (auto bit : ruleFlags)
        if ((rules & bit) && validRules(withoutCultureRule(rules, bit))) result |= bit;
    return result;
}
// Each hold starts a new game with an authored regional identity, then drifts
// freely over time with no pull back toward its starting rules.
inline constexpr std::array<LegacyHoldTerms, 10> starterHoldTerms{{
    {whiterunHold, {Open, TradeOne}},
    {falkreathHold, {ThreeOpen | Reverse, TradeOne}},
    {haafingarHold, {Open | Same | Plus, TradeAll}},
    {hjaalmarchHold, {ThreeOpen | Decimation, TradeDirect}},
    {paleHold, {Open | Dominion, TradeOne}},
    {riftHold, {Open | SuddenDeath, TradeDiff}},
    {winterholdHold, {Open | Affinity, TradeOne}},
    {eastmarchHold, {Open | Legion, TradeDiff}},
    {reachHold, {Open | Ascension, TradeDiff}},
    {solstheimRegion, {ThreeOpen | Swap | FallenAce, TradeDirect}},
}};
inline HoldTerms starterTerms(unsigned hold) {
    for (const auto& entry : starterHoldTerms)
        if (entry.hold == hold) return entry.terms;
    return plainTerms;
}
inline constexpr unsigned regionalHistorySteps = 2;
inline HoldTerms regionalHistory(unsigned& random, unsigned steps = regionalHistorySteps) {
    auto terms = plainTerms;
    for (unsigned n = 0; n < steps; ++n)
        terms.rules = driftedRules(terms.rules, legalAdditions(terms.rules), legalRemovals(terms.rules), random);
    terms.trade = driftedTrade({TradeOne, TradeDiff, TradeDirect, TradeAll}, random);
    return terms;
}
inline void initializeRegionalCalendar(CollectionSave& s, unsigned hold, unsigned hour) {
    auto& r = s.culture.regions[hold];
    if (r.nextRuleChange) return;
    r.ruleRandom = invitationHash(hold ^ hour ^ s.economyRandom ^ 0x52554C45u) | 1u;
    r.tradeRandom = invitationHash(hold ^ hour ^ s.economyRandom ^ 0x54524144u) | 1u;
    // A hold with no terms yet belongs to a game that is just beginning.
    if (!s.holds.contains(hold)) s.holds[hold] = starterTerms(hold);
    r.nextRuleChange = nextRegionalChange(hour, r.ruleRandom);
    r.nextTradeChange = nextRegionalChange(hour, r.tradeRandom, true);
}
inline unsigned protectedRegionalRules(const CollectionSave& s, unsigned hold, unsigned hour) {
    unsigned mask = 0;
    const auto& r = regionalCulture(s, hold);
    for (unsigned n = 0; n < ruleFlags.size(); ++n)
        if (r.ruleProtection[n] > hour) mask |= ruleFlags[n];
    return mask;
}
inline bool regionalRulesAllowed(const CollectionSave& s, unsigned hold, unsigned rules, unsigned hour) {
    return validRules(rules) && !((holdTerms(s, hold).rules ^ rules) & protectedRegionalRules(s, hold, hour));
}
inline unsigned regionalAdditions(const CollectionSave& s, unsigned hold, unsigned candidates, unsigned hour) {
    const auto local = holdTerms(s, hold).rules;
    unsigned result = 0;
    for (auto bit : ruleFlags)
        if ((candidates & bit) && !(local & bit) && regionalRulesAllowed(s, hold, withSpreadRule(local, bit), hour))
            result |= bit;
    return result;
}
inline unsigned regionalRemovals(const CollectionSave& s, unsigned hold, unsigned hour) {
    const auto local = holdTerms(s, hold).rules;
    unsigned result = 0;
    for (auto bit : ruleFlags)
        if ((local & bit) && regionalRulesAllowed(s, hold, withoutCultureRule(local, bit), hour)) result |= bit;
    return result;
}
inline bool regionalTradeAllowed(const CollectionSave& s, unsigned hold, unsigned trade, unsigned hour) {
    if (trade < TradeOne || trade > TradeAll) return false;
    const auto old = holdTerms(s, hold).trade;
    const auto& r = regionalCulture(s, hold);
    return trade == old || ((!old || r.tradeProtection[old - 1] <= hour) && r.tradeProtection[trade - 1] <= hour);
}
// All permanent changes share protection and scheduling, including player
// spreading/abolition and future services that edit a hold's terms.
inline bool applyRegionalTerms(CollectionSave& s, unsigned hold, HoldTerms terms, unsigned hour) {
    if (!regionProfile(hold) || hour > 100000000 || !regionalRulesAllowed(s, hold, terms.rules, hour) ||
        !regionalTradeAllowed(s, hold, terms.trade, hour))
        return false;
    const auto before = holdTerms(s, hold);
    if (before.rules == terms.rules && before.trade == terms.trade) return false;
    initializeRegionalCalendar(s, hold, hour);
    auto& r = s.culture.regions[hold];
    if (before.rules != terms.rules) {
        const auto changed = before.rules ^ terms.rules;
        for (unsigned n = 0; n < ruleFlags.size(); ++n)
            if (changed & ruleFlags[n]) r.ruleProtection[n] = hour + regionalRuleProtectionHours;
        r.added = terms.rules & ~before.rules;
        r.removed = before.rules & ~terms.rules;
        r.changedAt = hour;
        r.nextRuleChange = nextRegionalChange(hour, r.ruleRandom);
        r.deferred &= ~1u;
        // An unanswered offer describes the former terms. Keep the visit's asked
        // list, so this does not grant extra spread opportunities.
        if (r.offer.status == 1) r.offer.status = 2;
    }
    if (before.trade != terms.trade) {
        if (before.trade) r.tradeProtection[before.trade - 1] = hour + regionalTradeProtectionHours;
        r.tradeProtection[terms.trade - 1] = hour + regionalTradeProtectionHours;
        r.nextTradeChange = nextRegionalChange(hour, r.tradeRandom, true);
        r.deferred &= ~2u;
    }
    s.holds[hold] = terms;
    return true;
}
inline unsigned naturalRegionalRules(const CollectionSave& s, unsigned hold, unsigned hour, unsigned& random) {
    return driftedRules(holdTerms(s, hold).rules, regionalAdditions(s, hold, RuleMask, hour),
                        regionalRemovals(s, hold, hour), random);
}
inline bool tickRegionalRules(CollectionSave& s, unsigned hour, unsigned heldHold = 0) {
    if (hour > 100000000) return false;
    bool changed = false;
    for (const auto& hold : holds) {
        initializeRegionalCalendar(s, hold.id, hour);
        auto& r = s.culture.regions[hold.id];
        if (hold.id == heldHold || (s.culture.pending.kind && s.culture.pending.hold == hold.id)) {
            if (hour >= r.nextRuleChange) r.deferred |= 1;
            if (hour >= r.nextTradeChange) r.deferred |= 2;
            continue;
        }
        if (r.deferred & 1) r.nextRuleChange = hour;
        if (r.deferred & 2) r.nextTradeChange = hour;
        r.deferred = 0;
        unsigned steps = 0;
        while (std::min(r.nextRuleChange, r.nextTradeChange) <= hour) {
            // Normal absences replay their calendar in order. Coalesce only extreme
            // time jumps (years) to keep a malformed or heavily edited clock bounded.
            if (++steps == 128) {
                if (r.nextRuleChange <= hour) r.nextRuleChange = hour;
                if (r.nextTradeChange <= hour) r.nextTradeChange = hour;
            }
            const bool trade = r.nextTradeChange < r.nextRuleChange;
            const auto at = trade ? r.nextTradeChange : r.nextRuleChange;
            auto terms = holdTerms(s, hold.id);
            if (trade) {
                std::vector<unsigned> choices;
                for (unsigned t = TradeOne; t <= TradeAll; ++t)
                    if (t != terms.trade && regionalTradeAllowed(s, hold.id, t, at)) choices.push_back(t);
                if (!choices.empty()) terms.trade = driftedTrade(choices, r.tradeRandom);
            } else
                terms.rules = naturalRegionalRules(s, hold.id, at, r.ruleRandom);
            if (applyRegionalTerms(s, hold.id, terms, at))
                changed = true;
            else if (trade)
                r.nextTradeChange = nextRegionalChange(at, r.tradeRandom, true);
            else
                r.nextRuleChange = nextRegionalChange(at, r.ruleRandom);
        }
    }
    return changed;
}
}
