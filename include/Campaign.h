#pragma once
#include "Album.h"
#include "Opponents.h"
#include "Reputation.h"
#include "ExpansionRewards.h"
namespace ttcg {
// Stable profile IDs keep saves independent of roster order and actor replacement.
inline constexpr std::uint32_t whiterunHold = 1, falkreathHold = 2, paleHold = 5, hjaalmarchHold = 4,
                               winterholdHold = 7, riftHold = 6, solstheimRegion = 10, reachHold = 9, eastmarchHold = 8,
                               haafingarHold = 3;
struct HoldProfile {
    std::uint32_t id;
    const char* name;
};
// No hold has rules of its own. Each starts from a history of drift rolled for the
// save (RegionalRules.h), and changes from there by drift and by what the player carries.
inline constexpr std::array<HoldProfile, 10> holds{{
    {1, "Whiterun"},
    {2, "Falkreath"},
    {3, "Haafingar"},
    {4, "Hjaalmarch"},
    {5, "The Pale"},
    {6, "The Rift"},
    {7, "Winterhold"},
    {8, "Eastmarch"},
    {9, "The Reach"},
    {10, "Solstheim"},
}};
// The plain game: open hands, and the winner takes one card.
inline constexpr HoldTerms plainTerms{Open, TradeOne};
inline const HoldProfile* regionProfile(unsigned id) {
    for (const auto& h : holds)
        if (h.id == id) return &h;
    return nullptr;
}
inline const PlayerRecord& progress(const CollectionSave& s, int i) {
    static const PlayerRecord empty{};
    if (i < 0 || i >= static_cast<int>(opponents.size())) return empty;
    auto it = s.players.find(opponents[i].base);
    return it == s.players.end() ? empty : it->second;
}
inline PlayerRecord& progress(CollectionSave& s, int i) { return s.players[opponents.at(i).base]; }
inline void acceptOpponentChallenge(CollectionSave& s, int i) {
    if (i >= 0 && i < static_cast<int>(opponents.size())) progress(s, i).known = true;
}
inline HoldTerms holdTerms(const CollectionSave& s, std::uint32_t id = whiterunHold) {
    if (auto it = s.holds.find(id); it != s.holds.end()) return it->second;
    return plainTerms;
}
inline HoldTerms opponentTerms(const CollectionSave& s, int i, unsigned currentHold = 0) {
    if (i < 0 || i >= int(opponents.size())) return {};
    const auto& p = opponents[i];
    if (p.personalRules) return {p.rules, p.personalTrade};
    if (!isMaiq(p)) return holdTerms(s, p.hold ? p.hold : currentHold);
    // A saved game count keeps an encounter's terms stable through lobby visits,
    // album edits and reloads. Finishing or forfeiting advances the next draw.
    const auto& r = progress(s, i).competitive;
    std::mt19937 rng(p.base ^ ((r.wins + r.losses + r.draws) * seedSpread) ^ 0x4D414951u);
    return {randomTournamentRules(rng, Reverse), TradeOne};
}
// A traveller met on the road is not met again for a week.
inline constexpr unsigned travellerReturnHours = 7 * 24;
inline bool encounterReady(const CollectionSave& s, int i, unsigned hour) {
    if (i < 0 || i >= int(opponents.size())) return false;
    if (!opponents[i].traveller) return true;
    const auto it = s.encounterAfter.find(opponents[i].base);
    return it == s.encounterAfter.end() || hour >= it->second;
}
inline void finishTravellerEncounter(CollectionSave& s, int i, unsigned hour) {
    if (i >= 0 && i < int(opponents.size()) && opponents[i].traveller)
        s.encounterAfter[opponents[i].base] = hour + travellerReturnHours;
}
inline const char* holdName(std::uint32_t id) {
    for (auto h : holds)
        if (h.id == id) return h.name;
    return "Elsewhere";
}
inline bool unlockedOpponent(const CollectionSave& s, int i) {
    if (i < 0 || i >= static_cast<int>(opponents.size()) || progress(s, i).unavailable ||
        s.accessBlocked.contains(opponents[i].base))
        return false;
    if (opponents[i].base == 0x1334F && s.brandSheiJailed) return false;
    if (opponents[i].base == 0x2427D && !s.erandurReady) return false;
    if (opponents[i].base == 0x411BA && !s.valdrRescued) return false;
    return true;
}
inline bool grantStarter(CollectionSave& s) {
    if (s.starter) return false;
    for (auto& c : cards)
        if (c.starter && count(s.player, c.form) >= 1000000) return false;
    for (auto& c : cards)
        if (c.starter) {
            ++s.player[c.form];
            s.discovered[c.form] = 1;
        }
    if (std::all_of(s.deck.begin(), s.deck.end(), [](auto id) { return id == 0; })) {
        unsigned slot = 0;
        for (const auto& c : cards)
            if (c.starter && slot < s.deck.size()) s.deck[slot++] = c.form;
    }
    saveActiveDeck(s);
    s.starter = true;
    return true;
}
inline constexpr int albumPrice = 100;
template <class Bank> bool buyAlbum(CollectionSave& s, Bank& bank) {
    if (s.starter || s.developmentCardsGranted || s.contract.pending() || s.goldCredit || bank.count(0, 0) < albumPrice)
        return false;
    for (auto& c : cards)
        if (c.starter && count(s.player, c.form) >= 1000000) return false;
    const int paid = -bank.change(0, 0, -albumPrice);
    if (paid == albumPrice && grantStarter(s)) return true;
    if (paid > 0) s.goldCredit += paid - bank.change(0, 0, paid);
    return false;
}
inline bool claimAlbum(CollectionSave& s, bool hasItem) {
    return hasItem && !s.starter && !s.developmentCardsGranted && !s.contract.pending() && !s.goldCredit &&
           grantStarter(s);
}
// Child requests vary by actor and day, without retaining game history.
inline unsigned childRequestedRule(const CollectionSave& s, std::uint32_t base, unsigned day,
                                   unsigned currentRules = 0) {
    const auto seed = base + day;
    if (seed % 3 != 0) return 0;
    constexpr std::array<unsigned, 4> choices{Same, Plus, Reverse, Open};
    for (unsigned step = 0; step < choices.size(); ++step) {
        const auto rule = choices[(seed + step) % choices.size()];
        if (validRules(currentRules | rule) && !(currentRules & rule) && !(s.encounteredRules & rule)) return rule;
    }
    for (unsigned step = 0; step < choices.size(); ++step) {
        auto rule = choices[(seed + step) % choices.size()];
        if (validRules(currentRules | rule) && !(currentRules & rule)) return rule;
    }
    return 0;
}
struct ChildProfile {
    std::uint32_t base;
    const char* name;
    int skill;
    const char* group;
};
// Practice collections are separate from the adult roster and tournament field.
inline constexpr std::array<ChildProfile, 17> childProfiles{{{0x1347E, "Frodnar", 0, "Beast"},
                                                             {0x13477, "Dorthe", 0, "Nord"},
                                                             {0x132A9, "Svari", 0, "Beastfolk"},
                                                             {0x13363, "Hroar", 0, "Beast"},
                                                             {0x13294, "Knud", 0, "Nord"},
                                                             {0x13BAD, "Mila Valentia", 0, "Imperial"},
                                                             {0x13BAF, "Lars Battle-Born", 1, "Nord"},
                                                             {0x19C01, "Gralnach", 1, "Orc"},
                                                             {0x13B78, "Skuli", 1, "Construct"},
                                                             {0x19A2C, "Clinton Lylvieve", 1, "Breton"},
                                                             {0x1337A, "Samuel", 1, "Khajiit"},
                                                             {0x135E5, "Agni", 1, "Spirit"},
                                                             {0x13BA9, "Braith", 2, "Redguard"},
                                                             {0x1434D, "Nelkir", 2, "Daedra"},
                                                             {0x1434B, "Dagny", 2, "High Elf"},
                                                             {0x1329B, "Minette Vinius", 2, "Imperial"},
                                                             {0x136BA, "Sissel", 2, "Spirit"}}};
inline const ChildProfile& childProfile(std::uint32_t base) {
    for (const auto& p : childProfiles)
        if (p.base == base) return p;
    static constexpr ChildProfile fallback{0, "", 0, "Beast"};
    return fallback;
}
// A child's three practice grades are Beginner, Regular and Expert.
inline int childLevel(std::uint32_t base) { return childProfile(base).skill * 2; }
inline const char* childSkillName(std::uint32_t base) { return skillLevelNames[childLevel(base)]; }
inline std::pair<int, int> childTiers(std::uint32_t base) {
    return std::array{std::pair{1, 2}, std::pair{3, 4}, std::pair{5, 7}}[childProfile(base).skill];
}
inline Stock childStock(std::uint32_t base) {
    const auto& profile = childProfile(base);
    const auto [low, high] = childTiers(base);
    std::vector<CardID> pool, themed, reverse;
    for (const auto& c : cards)
        if (officialCard(c) && c.available && !c.pending && !c.unique && std::string_view(c.rarity) != "Legendary") {
            if (c.tier <= 2) reverse.push_back(c.form);
            if (c.tier < low || c.tier > high || (profile.skill == 0 && std::string_view(c.rarity) == "Epic")) continue;
            pool.push_back(c.form);
            if (std::string_view(c.groups).find(profile.group) != std::string_view::npos) themed.push_back(c.form);
        }
    std::mt19937 rng(base);
    std::shuffle(pool.begin(), pool.end(), rng);
    std::shuffle(themed.begin(), themed.end(), rng);
    std::shuffle(reverse.begin(), reverse.end(), rng);
    Stock stock;
    for (unsigned n = 0; n < std::min(std::size_t(12), themed.size()); ++n) stock[themed[n]] = 1;
    for (auto id : pool) {
        if (stock.size() >= 24) break;
        stock[id] = 1;
    }
    // Higher practice decks keep a small low-tier reserve for Reverse. It never
    // dilutes their ordinary hands and cannot be traded into the adult economy.
    if (low > 2)
        for (unsigned n = 0; n < std::min(std::size_t(6), reverse.size()); ++n) stock[reverse[n]] = 1;
    return stock;
}
inline void recordCompetitiveGame(CollectionSave& s, int i, int winner, unsigned rules) {
    if (i < 0 || i >= static_cast<int>(opponents.size()) || winner < -1 || winner > 1) return;
    auto& r = progress(s, i).competitive;
    auto& value = winner == 0 ? r.wins : winner == 1 ? r.losses : r.draws;
    value = std::min(value + 1, 1000000u);
    progress(s, i).known = true;
    s.encounteredRules |= rules & RuleMask;
}
inline void recordCampaignResult(CollectionSave& s, int i, int winner, bool competitive, unsigned rules,
                                 bool reputationStake = false) {
    if (i < 0 || i >= static_cast<int>(opponents.size()) || winner < -1 || winner > 1 || !competitive ||
        !reputationStake)
        return;
    recordCompetitiveGame(s, i, winner, rules);
    if (winner == 0) recordReputationWin(s, i);
}
inline Stock personalPool(int i) {
    Stock pool;
    if (i < 0 || i >= static_cast<int>(opponents.size())) return pool;
    if (auto it = opponentPools().find(opponents[i].base); it != opponentPools().end()) return it->second;
    for (auto id : opponents[i].collection)
        if (id) ++pool[id];
    return pool;
}
inline Stock unclaimedPersonalPool(const CollectionSave& s, int i) {
    auto pool = personalPool(i);
    std::erase_if(pool, [&](const auto& item) {
        const int c = cardIndex(item.first);
        return c < 0 || (cards[c].unique && uniqueCardClaimed(s, item.first));
    });
    return pool;
}
inline bool opponentCardAllowed(const Card& card, int i) {
    if (i >= 0 && i < int(opponents.size()) && isMaiq(opponents[i])) {
        const auto* expansion = expansionCard(card);
        return (card.tier >= 6 && card.tier <= 7) || card.form == opponents[i].signature ||
               (card.unique && !card.pending && (!card.available || (expansion && expansion->tournamentPrizes)));
    }
    // Skill constrains starting stock, not ownership. Acquired cards must remain
    // playable so their previous owner can win them back, regardless of tier.
    return true;
}
inline Stock playableOpponentStock(const Stock& stock, int i) {
    Stock permitted;
    for (auto [id, n] : stock) {
        const int c = cardIndex(id);
        if (n > 0 && c >= 0 && opponentCardAllowed(cards[c], i)) permitted[id] = n;
    }
    return permitted;
}
inline bool opponentHasCards(const CollectionSave& s, int i) {
    if (i < 0 || i >= static_cast<int>(opponents.size())) return false;
    const auto& p = opponents[i];
    const auto found = s.opponents.find(p.reference);
    const bool unclaimed = found == s.opponents.end();
    // A readiness query needs only one legal hand, not a rebuilt stock map. Both
    // finishes share the same identity limit; unclaimed uniques stay reserved.
    std::array<std::pair<CardID, int>, 5> used{};
    unsigned identities = 0, total = 0;
    auto enough = [&](CardID id, int amount) {
        if (amount <= 0) return false;
        const int c = cardIndex(id);
        if (c < 0 || !opponentCardAllowed(cards[c], i)) return false;
        if (unclaimed && cards[c].unique && uniqueCardClaimed(s, id)) return false;
        id = baseCardID(id);
        unsigned at = 0;
        while (at < identities && used[at].first != id) ++at;
        if (at == identities) used[identities++] = {id, 0};
        const int added = std::min(amount, (cards[c].unique ? 1 : 2) - used[at].second);
        used[at].second += added;
        total += added;
        return total >= 5;
    };
    if (!unclaimed) {
        for (auto [id, n] : found->second)
            if (enough(id, n)) return true;
    } else if (auto pool = opponentPools().find(p.base); pool != opponentPools().end()) {
        for (auto [id, n] : pool->second)
            if (enough(id, n)) return true;
    } else
        for (auto id : p.collection)
            if (enough(id, 1)) return true;
    return false;
}
inline const char* cardsPreventingPlay(const Stock& player, const Stock& rival, int i) {
    if (playableCount(playableOpponentStock(rival, i)) < 5) return "They don't have enough cards for a game.";
    if (playableCount(player) < 5) return "You don't have enough cards for a game.";
    return "";
}
inline Stock reverseReserveStock(std::uint32_t base) {
    std::vector<CardID> low;
    for (const auto& c : cards)
        if (officialCard(c) && c.available && !c.pending && !c.unique && c.tier <= 2 &&
            std::string_view(c.rarity) == "Common")
            low.push_back(c.form);
    std::mt19937 rng(base ^ 0x52455652u);
    std::shuffle(low.begin(), low.end(), rng);
    Stock stock;
    for (std::size_t n = 0; n < std::min<std::size_t>(6, low.size()); ++n) stock[low[n]] = 1;
    return stock;
}
inline void seedReverseReserve(CollectionSave& s, int i, std::uint32_t key) {
    if (i < 0 || i >= int(opponents.size()) || opponents[i].level < 4 || isMaiq(opponents[i])) return;
    if (!s.opponents.contains(key)) s.opponents[key] = unclaimedPersonalPool(s, i);
    auto& stock = s.opponents[key];
    int lowCopies = 0;
    for (auto [id, n] : stock)
        if (n > 0 && cardIndex(id) >= 0 && cards[cardIndex(id)].tier <= 2) lowCopies += std::min(n, deckLimit(id));
    if (lowCopies >= 5) return;
    for (auto [id, n] : reverseReserveStock(opponents[i].base)) {
        if (count(stock, id) == 0) {
            stock[id] = n;
            if (++lowCopies >= 6) break;
        }
    }
}
inline int handRuleScore(const Hand& hand, unsigned rules) {
    // Estimate the board this hand can create without peeking at the player's deck.
    // Placement search still uses the full live rules when choosing each move.
    Match sample(indices(hand), indices(hand), 1, rules & ~Swap);
    sample.board = {};
    for (int h = 0; h < 5; ++h) sample.board[h] = {cardIndex(hand[h]), 1, h};
    int score = 0;
    for (int h = 0; h < 5; ++h) {
        const auto id = hand[h];
        const int i = cardIndex(id);
        const auto& card = cards[i];
        for (int value : card.sides)
            score += 4 * (rules & Reverse ? reversedRank(value) - sample.affinityModifier(i)
                                          : value + sample.affinityModifier(i));
        if ((rules & Affinity) && card.affinityMask) score += 2;
        for (int o = h + 1; o < 5; ++o) {
            const int j = cardIndex(hand[o]);
            const auto& other = cards[j];
            const auto groups = cardGroups[i] & cardGroups[j];
            if (groups && (rules & (Legion | Decimation | Dominion)))
                score +=
                    (((rules & Decimation) && !(rules & Reverse)) || ((rules & Legion) && (rules & Reverse))) ? -4 : 4;
            if (rules & Same)
                for (int s = 0; s < 4; ++s)
                    if (card.sides[s] == other.sides[(s + 2) % 4]) score += 2;
            if (rules & Plus) {
                std::array<int, 21> sums{};
                for (int s = 0; s < 4; ++s) ++sums[std::size_t(card.sides[s] + other.sides[(s + 2) % 4])];
                for (int freq : sums)
                    if (freq >= 2) score += freq;
            }
        }
    }
    return score;
}
inline Hand orderHandForPlay(Hand hand, unsigned rules) {
    if (!(rules & Order)) return hand;
    std::stable_sort(hand.begin(), hand.end(), [&](CardID a, CardID b) {
        return rules & Reverse ? cardPower(a) < cardPower(b) : cardPower(a) > cardPower(b);
    });
    return hand;
}
inline Hand selectTournamentHand(const Stock& permitted, std::uint32_t seed, unsigned circuit, unsigned rules) {
    const auto cap = tournamentDeckCap(circuit);
    std::vector<CardID> pool;
    for (auto [id, n] : permitted)
        for (int copy = 0; copy < std::min(n, deckLimit(id)); ++copy) pool.push_back(id);
    if (pool.size() < 5) return {};
    std::mt19937 rng(seed ^ 0x70570E1u);
    std::shuffle(pool.begin(), pool.end(), rng);
    std::stable_sort(pool.begin(), pool.end(), [&](CardID a, CardID b) {
        const bool la = std::string_view(cards[cardIndex(a)].rarity) == "Legendary";
        const bool lb = std::string_view(cards[cardIndex(b)].rarity) == "Legendary";
        if (la != lb) return !la;
        return cardPower(a) < cardPower(b);
    });
    Hand hand{};
    Stock used;
    unsigned at = 0;
    int legs = 0;
    for (auto id : pool) {
        const bool leg = std::string_view(cards[cardIndex(id)].rarity) == "Legendary";
        if (leg && legs >= cap.legendaries) continue;
        if (count(used, baseCardID(id)) < deckLimit(id)) {
            hand[at++] = id;
            ++used[baseCardID(id)];
            legs += leg;
            if (at == 5) return orderHandForPlay(hand, rules);
        }
    }
    return {};
}
inline Hand opponentHand(const Stock& stock, int i, std::uint32_t seed, unsigned rules = 0,
                         int tournamentCircuit = -1) {
    auto permitted = playableOpponentStock(stock, i);
    // Keep Experts/Masters' Reverse reserve from diluting their ordinary hands.
    if (!(rules & Reverse) && i >= 0 && i < int(opponents.size()) && opponents[i].level >= 4 && !isMaiq(opponents[i])) {
        Stock higher;
        for (auto [id, n] : permitted)
            if (n > 0 && cards[cardIndex(id)].tier >= 3) higher[id] = n;
        if (playableCount(higher) >= 5) permitted = std::move(higher);
    }
    if (playableCount(permitted) < 5) return {};
    const auto legalForCircuit = [&](const Hand& h) {
        return tournamentCircuit < 0 || validTournamentDeck(h, unsigned(tournamentCircuit));
    };
    if (i >= 0 && i < int(opponents.size()) && isMaiq(opponents[i]) && tournamentCircuit < 0)
        return orderHandForPlay(selectHand(permitted, seed), rules);
    if (rules & Reverse) {
        // Reverse uses the entire owned collection, including low cards outside a theme.
        std::vector<CardID> pool;
        for (auto [id, n] : permitted)
            for (int copy = 0; copy < std::min(n, deckLimit(id)); ++copy) pool.push_back(id);
        std::mt19937 rng(seed);
        std::shuffle(pool.begin(), pool.end(), rng);
        std::stable_sort(pool.begin(), pool.end(), [](auto a, auto b) {
            const auto& x = cards[cardIndex(a)];
            const auto& y = cards[cardIndex(b)];
            if ((x.tier <= 2) != (y.tier <= 2)) return x.tier <= 2;
            return std::accumulate(x.sides.begin(), x.sides.end(), 0) <
                   std::accumulate(y.sides.begin(), y.sides.end(), 0);
        });
        Hand hand{};
        Stock used;
        unsigned at = 0;
        int legs = 0;
        const int maxLegs = tournamentCircuit >= 0 ? tournamentDeckCap(unsigned(tournamentCircuit)).legendaries : 5;
        for (auto id : pool) {
            const bool leg = std::string_view(cards[cardIndex(id)].rarity) == "Legendary";
            if (leg && legs >= maxLegs) continue;
            if (count(used, baseCardID(id)) < deckLimit(id)) {
                hand[at++] = id;
                ++used[baseCardID(id)];
                legs += leg;
                if (at == 5) {
                    if (legalForCircuit(hand)) return orderHandForPlay(hand, rules);
                    break;
                }
            }
        }
        return tournamentCircuit >= 0 ? selectTournamentHand(permitted, seed, unsigned(tournamentCircuit), rules)
                                      : Hand{};
    }
    const bool ruleOptimize =
        (rules & (Ascension | Descension | Dominion | Legion | Decimation | Same | Plus | Affinity)) != 0 ||
        tournamentCircuit >= 0;
    if (ruleOptimize) {
        Hand best{};
        int bestScore = std::numeric_limits<int>::min();
        const auto first = selectHand(permitted, seed);
        if (validHand(first, permitted) && legalForCircuit(first)) {
            best = first;
            bestScore = handRuleScore(first, rules);
        }
        std::mt19937 rng(seed ^ 0xAFF171u);
        const unsigned tries = tournamentCircuit >= 0 ? 80u : 48u;
        for (unsigned n = 0; n < tries; ++n) {
            const auto next = selectHand(permitted, rng());
            if (!validHand(next, permitted) || !legalForCircuit(next)) continue;
            const int value = handRuleScore(next, rules);
            if (value > bestScore) {
                best = next;
                bestScore = value;
            }
        }
        if (bestScore > std::numeric_limits<int>::min()) return orderHandForPlay(best, rules);
        return tournamentCircuit >= 0 ? selectTournamentHand(permitted, seed, unsigned(tournamentCircuit), rules)
                                      : orderHandForPlay(first, rules);
    }
    // Original cards and later winnings share the same draw pool immediately.
    return orderHandForPlay(selectHand(permitted, seed), rules);
}
inline Hand childHand(const Stock& stock, std::uint32_t base, std::uint32_t seed, unsigned rules) {
    if (rules & Reverse) return opponentHand(stock, -1, seed, rules);
    const auto [low, high] = childTiers(base);
    Stock normal;
    for (auto [id, n] : stock) {
        const int i = cardIndex(id);
        if (i >= 0 && cards[i].tier >= low && cards[i].tier <= high) normal[id] = n;
    }
    return opponentHand(normal, -1, seed, rules);
}
inline void replenishOpponent(CollectionSave& s, int i, std::uint32_t actor, unsigned hour) {
    if (i < 0 || i >= static_cast<int>(opponents.size()) || !actor || s.contract.pending()) return;
    auto [entry, fresh] = s.opponents.try_emplace(actor);
    auto& stock = entry->second;
    const auto pool = personalPool(i);
    const int target = cardCount(pool);
    if (fresh)
        for (auto [id, n] : unclaimedPersonalPool(s, i))
            for (int copy = 0; copy < n; ++copy) ++stock[opponents[i].dynamic ? id : mintCard(s, id)];
    if (!opponents[i].restock) return;
    auto& next = progress(s, i).restockAt;
    if (!next) {
        next = hour + restockHours;
        return;
    }
    if (hour < next) return;
    next = hour + restockHours;
    std::vector<CardID> basics;
    for (auto [id, n] : pool) {
        const int index = cardIndex(id);
        if (index < 0) continue;
        const auto& c = cards[index];
        if (!c.unique && (std::string_view(c.rarity) == "Common" || std::string_view(c.rarity) == "Rare"))
            basics.push_back(baseCardID(id));
    }
    if (basics.size() < 4 && !opponents[i].traveller)
        for (auto& c : cards)
            if (c.starter && std::string_view(c.rarity) == "Common" &&
                std::find(basics.begin(), basics.end(), c.form) == basics.end())
                basics.push_back(c.form);
    // Replace up to five ordinary themed copies every three days; rare finishes
    // are minted once and high-rarity prizes are never automatically recreated.
    // A copy set aside for an active exchange offer still belongs here: cancelling
    // the offer returns it, so a restock must not replace it in the meantime.
    Stock offered;
    int offeredCopies = 0;
    for (const auto& [owner, e] : s.exchanges)
        if (e.active() && e.ledger == actor && e.reward) {
            ++offered[baseCardID(e.reward)];
            ++offeredCopies;
        }
    auto playable = [&] { return playableCount(playableOpponentStock(stock, i)) + offeredCopies; };
    unsigned added = 0;
    for (unsigned round = 0; round < 2 && playable() < target && added < 5; ++round)
        for (unsigned n = 0; n < basics.size() && playable() < target && added < 5; ++n) {
            auto id = basics[(hour + n) % basics.size()];
            if (count(stock, id) + count(stock, id | foilFlag) + count(offered, id) < 2) {
                ++stock[mintCard(s, id)];
                ++added;
            }
        }
}
}
