#pragma once
#include "RuleCultureState.h"
#include "TournamentState.h"
#include "OpponentState.h"
#include "Match.h"
#include "Wagers.h"
#include "ExchangeState.h"
#include <bit>
#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <numeric>
#include <random>
#include <string_view>
#include <string>
#include <vector>
#include <format>
#include <unordered_map>
namespace ttcg {
using CardID = std::uint32_t; // Virtual card identity, independent of catalog position.
using Hand = std::array<CardID, 5>;
using Stock = std::map<CardID, int>;
inline constexpr CardID foilFlag = 0x80000000u;
inline CardID baseCardID(CardID id) { return id & ~foilFlag; }
inline bool isFoil(CardID id) { return (id & foilFlag) != 0; }
inline int cardIndex(CardID id) {
    id = baseCardID(id);
    // The built-in prefix is immutable; expansions append contiguous session IDs.
    // Keep the index independent of expansion metadata and save/load lifetimes.
    if (id >= expansionCardBase) {
        const auto i = baseCards.size() + std::size_t(id - expansionCardBase);
        return i < cards.size() && cards[i].form == id ? static_cast<int>(i) : -1;
    }
    if (id >= missingCardBase) return -1;
    static const auto indices = []() {
        std::unordered_map<CardID, int> result;
        result.reserve(baseCards.size());
        for (std::size_t i = 0; i < baseCards.size(); ++i) result.emplace(baseCards[i].form, static_cast<int>(i));
        return result;
    }();
    const auto found = indices.find(id);
    return found == indices.end() ? -1 : found->second;
}
inline CardID namedCardID(std::string_view key) {
    if (key.starts_with("tessera:")) {
        key.remove_prefix(8);
        for (const auto& c : baseCards)
            if (key == c.id) return c.form;
        return 0;
    }
    return expansionCardID(key);
}
inline std::string namedCardKey(CardID id) {
    const int i = cardIndex(id);
    if (i < 0) return {};
    return (officialCard(cards[i]) ? "tessera:" : "") + std::string(cards[i].id);
}
// Finish belongs to a copy, never to the gameplay catalog or card strength.
inline CardID displayCardID(int i) {
    return i < 0 || i >= int(cards.size() * 2) ? 0
                                               : cards[i % cards.size()].form | (i >= int(cards.size()) ? foilFlag : 0);
}
inline int displayIndex(CardID id) {
    const int i = cardIndex(id);
    return i < 0 ? -1 : i + (isFoil(id) ? int(cards.size()) : 0);
}
inline int finishMultiplier(CardID id) {
    if (!isFoil(id)) return 1;
    const auto rarity = std::string_view(cards[cardIndex(id)].rarity);
    return rarity == "Legendary" ? 20 : rarity == "Epic" ? 12 : 8;
}
inline int cardValue(CardID id) {
    const int i = cardIndex(id);
    if (i < 0) return 0;
    const auto& c = cards[i];
    const std::string_view rarity = c.rarity;
    const int factor = rarity == "Legendary" ? 8 : rarity == "Epic" ? 4 : rarity == "Rare" ? 2 : 1;
    return c.tier * 8 * factor * finishMultiplier(id);
}
inline int prizeValue(CardID id) {
    const int i = cardIndex(id);
    return i < 0 ? -1 : cardValue(id) * 100 + std::accumulate(cards[i].sides.begin(), cards[i].sides.end(), 0);
}
// Weighted rank costs from data/rank-policy.json (1..A).
inline constexpr std::array<int, 11> sideRankCosts{0, 1, 2, 3, 4, 5, 6, 9, 13, 18, 24};
inline int cardPower(const Card& c) {
    int total = 0;
    for (int side : c.sides) total += sideRankCosts[std::size_t(std::clamp(side, 0, 10))];
    return total;
}
inline int cardPower(CardID id) {
    const int i = cardIndex(id);
    return i < 0 ? 0 : cardPower(cards[i]);
}
inline int deckPower(const Hand& hand) {
    int total = 0;
    for (auto id : hand)
        if (id) total += cardPower(id);
    return total;
}
inline int deckLegendaries(const Hand& hand) {
    int total = 0;
    for (auto id : hand)
        if (const int i = cardIndex(id); i >= 0 && std::string_view(cards[i].rarity) == "Legendary") ++total;
    return total;
}
struct TournamentDeckCap {
    int power;
    int legendaries;
};
// Tournament deck budgets: weighted rank-cost total and Legendary count per circuit.
inline constexpr std::array<TournamentDeckCap, 3> tournamentDeckCaps{{{105, 1}, {165, 1}, {225, 2}}};
inline constexpr TournamentDeckCap tournamentDeckCap(unsigned circuit) {
    return tournamentDeckCaps[std::min(circuit, 2u)];
}
inline bool validTournamentDeck(const Hand& hand, unsigned circuit) {
    const auto cap = tournamentDeckCap(circuit);
    return deckPower(hand) <= cap.power && deckLegendaries(hand) <= cap.legendaries;
}
inline std::string tournamentDeckViolation(const Hand& hand, unsigned circuit) {
    const auto cap = tournamentDeckCap(circuit);
    const int power = deckPower(hand), legs = deckLegendaries(hand);
    const char* name = circuit == 2 ? "Masters" : circuit == 1 ? "Invitational" : "Regular";
    if (legs > cap.legendaries)
        return std::format("{} allows at most {} Legendary card{}.", name, cap.legendaries,
                           cap.legendaries == 1 ? "" : "s");
    if (power > cap.power) return std::format("Deck power {} exceeds the {} cap ({}).", power, name, cap.power);
    return {};
}
inline int count(const Stock& stock, CardID id) {
    auto i = stock.find(id);
    return i == stock.end() ? 0 : i->second;
}
inline int deckLimit(CardID id) {
    const int i = cardIndex(id);
    return i < 0 ? 0 : cards[i].unique ? 1 : 2;
}
// A deck may have empty slots. The cards it does hold must be owned and within the copy limits.
inline bool validDeck(const Hand& hand, const Stock& stock) {
    Stock need, identities;
    for (auto id : hand) {
        if (!id) continue;
        if (cardIndex(id) < 0) return false;
        ++need[id];
        if (++identities[baseCardID(id)] > deckLimit(id)) return false;
    }
    for (auto [id, n] : need)
        if (count(stock, id) < n || n > deckLimit(id)) return false;
    return true;
}
// A hand to play with: a deck with every slot filled.
inline bool validHand(const Hand& hand, const Stock& stock) {
    return std::none_of(hand.begin(), hand.end(), [](CardID id) { return !id; }) && validDeck(hand, stock);
}
// Hands over as much of a gold credit as `pay` will take, and keeps the rest owed.
// `pay` is given the amount and answers how much of it moved.
template <class Pay> void payGoldCredit(int& credit, Pay pay) {
    if (credit > 0) credit -= std::clamp(pay(credit), 0, credit);
}
// Preserve slot order, retaining the earliest owned copies of duplicate cards.
inline void retainOwnedDeck(Hand& deck, const Stock& stock) {
    Stock used, identities;
    for (auto& id : deck)
        if (id) {
            if (cardIndex(id) < 0 && baseCardID(id) >= missingCardBase && baseCardID(id) < expansionCardBase &&
                count(stock, id) > 0)
                continue;
            if (cardIndex(id) < 0 || count(used, id) >= count(stock, id) ||
                count(identities, baseCardID(id)) >= deckLimit(id)) {
                id = 0;
                continue;
            }
            ++used[id];
            ++identities[baseCardID(id)];
        }
}
inline int cardCount(const Stock& stock) {
    int n = 0;
    for (auto [id, amount] : stock)
        if (cardIndex(id) >= 0) n += amount;
    return n;
}
inline int playableCount(const Stock& stock) {
    Stock identities;
    for (auto [id, amount] : stock)
        if (cardIndex(id) >= 0) identities[baseCardID(id)] += amount;
    int n = 0;
    for (auto [id, amount] : identities) n += std::min(amount, deckLimit(id));
    return n;
}
inline Hand selectHand(const Stock& stock, std::uint32_t seed) {
    std::vector<CardID> pool;
    for (auto [id, n] : stock)
        if (cardIndex(id) >= 0)
            for (int i = 0; i < std::min(n, deckLimit(id)); ++i) pool.push_back(id);
    Hand result{};
    if (pool.size() < 5) return result;
    std::mt19937 rng(seed);
    std::shuffle(pool.begin(), pool.end(), rng);
    Stock used;
    unsigned at = 0;
    for (auto id : pool)
        if (count(used, baseCardID(id)) < deckLimit(id)) {
            ++used[baseCardID(id)];
            result[at++] = id;
            if (at == 5) return result;
        }
    return Hand{};
}
inline std::array<int, 5> indices(const Hand& hand) {
    std::array<int, 5> result{};
    for (int i = 0; i < 5; ++i) result[i] = cardIndex(hand[i]);
    return result;
}
inline int prizeChoice(const Hand& hand) {
    int best = 0, value = -1;
    for (int h = 0; h < 5; ++h) {
        int v = prizeValue(hand[h]);
        if (v > value) {
            value = v;
            best = h;
        }
    }
    return best;
}
enum TradeRule : unsigned { TradeNone = 0, TradeOne = 1, TradeDiff = 2, TradeDirect = 3, TradeAll = 4 };
inline const char* tradeName(unsigned trade) {
    constexpr const char* names[] = {"None", "One", "Diff", "Direct", "All"};
    return trade <= TradeAll ? names[trade] : "None";
}
struct Contract {
    bool held = false, paying = false;
    int wager = 0, outcome = -2;
    std::uint32_t opponent = 0;
    std::uint32_t wagerLedger = 0;
    std::array<Hand, 2> hands{};
    std::array<Stock, 2> escrow{}, credits{};
    unsigned trade = 0, selected = 0;
    bool completed = false, forfeited = false;
    std::array<int, 2> finalScore{5, 5};
    std::array<int, 10> finalOwners{0, 0, 0, 0, 0, 1, 1, 1, 1, 1};
    unsigned rule() const { return trade; }
    bool pending() const { return held || paying; }
    bool capture(const Match& match) {
        if (!held || completed || !match.finished()) return false;
        std::array<bool, 10> seen{}, origins{}, played{};
        auto owners = finalOwners;
        for (int p = 0; p < 2; ++p)
            for (int h = 0; h < 5; ++h) {
                const auto origin = match.origins[p][h];
                if (origin < 0 || origin >= 10 || origins[origin] ||
                    match.hands[p][h] != cardIndex(hands[origin / 5][origin % 5]))
                    return false;
                origins[origin] = true;
                played[origin] = match.used[p][h];
                owners[origin] = p;
            }
        for (const auto& slot : match.board) {
            if (slot.origin < 0 || slot.origin >= 10 || slot.owner < 0 || slot.owner > 1 || seen[slot.origin])
                return false;
            const int p = slot.origin / 5, h = slot.origin % 5;
            if (slot.card != cardIndex(hands[p][h])) return false;
            seen[slot.origin] = true;
            owners[slot.origin] = slot.owner;
        }
        for (int origin = 0; origin < 10; ++origin)
            if (seen[origin] != played[origin]) return false;
        finalOwners = owners;
        finalScore = match.score();
        completed = true;
        outcome = finalScore[0] == finalScore[1] ? -1 : finalScore[0] > finalScore[1] ? 0 : 1;
        return true;
    }
    void forfeit() {
        if (held && !completed) {
            completed = true;
            forfeited = true;
            outcome = 1;
            finalScore = {0, 10};
            finalOwners.fill(1);
        }
    }
    unsigned required(int winner) const {
        if (winner < 0) return 0;
        switch (rule()) {
            case TradeOne: return 1;
            case TradeDiff: return std::min(5, std::abs(finalScore[0] - finalScore[1]));
            case TradeAll: return 5;
            default: return 0;
        }
    }
    bool choicePending() const {
        return held && outcome == 0 && (rule() == TradeOne || rule() == TradeDiff) && required(0) > 0;
    }
    unsigned automaticChoice(int winner) const {
        if (winner < 0) return 0;
        std::array<int, 5> order{0, 1, 2, 3, 4};
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
            auto value = [&](int h) { return prizeValue(hands[1 - winner][h]); };
            return value(a) > value(b);
        });
        unsigned mask = 0;
        for (unsigned n = 0; n < required(winner); ++n) mask |= 1u << order[n];
        return mask;
    }
    std::array<int, 10> transfers(int winner, unsigned mask) const {
        std::array<int, 10> owners{0, 0, 0, 0, 0, 1, 1, 1, 1, 1};
        if (rule() == TradeDirect && completed)
            owners = finalOwners;
        else if (winner >= 0)
            for (int h = 0; h < 5; ++h)
                if (mask & (1u << h)) owners[(1 - winner) * 5 + h] = winner;
        return owners;
    }
    template <class Bank> bool flush(Bank& bank) {
        if (!paying) return true;
        for (int p = 0; p < 2; ++p)
            for (auto& [id, n] : credits[p])
                if (n > 0) {
                    int added = std::clamp(bank.change(p, id, n), 0, n);
                    n -= added;
                    if (n) return false;
                }
        paying = false;
        credits = {};
        return true;
    }
    template <class Bank> bool settleSelection(Bank& bank, int winner, unsigned mask) {
        if (paying) return flush(bank);
        if (!held) return true;
        if (winner < -1 || winner > 1 || (mask & ~31u)) return false;
        if (completed && winner != outcome) return false;
        if (rule() > TradeOne && winner >= 0 && !completed) return false;
        if (std::popcount(mask) != static_cast<int>(required(winner))) return false;
        auto next = escrow;
        if (winner >= 0 && wager) {
            next[1 - winner][0] -= wager;
            next[winner][0] += wager;
        }
        if (rule() != TradeNone) {
            const auto owners = transfers(winner, mask);
            for (int origin = 0; origin < 10; ++origin)
                if (owners[origin] != origin / 5) {
                    auto id = hands[origin / 5][origin % 5];
                    --next[origin / 5][id];
                    ++next[owners[origin]][id];
                }
        }
        for (const auto& stock : next)
            for (auto [id, n] : stock)
                if (n < 0) return false;
        selected = mask;
        credits = std::move(next);
        held = false;
        paying = true;
        escrow = {};
        return flush(bank);
    }
    template <class Bank>
    bool reserve(Bank& bank, const std::array<Hand, 2>& decks, unsigned kind, int gold, std::uint32_t actor) {
        if (pending() || kind > TradeAll || gold < 0 || gold > maximumWager || !actor) return false;
        std::array<Stock, 2> need{};
        for (int p = 0; p < 2; ++p) {
            Stock identities;
            for (auto id : decks[p])
                if (cardIndex(id) < 0 || ++identities[baseCardID(id)] > deckLimit(id)) return false;
            if (kind)
                for (auto id : decks[p]) ++need[p][id];
            if (gold) need[p][0] = gold;
            for (auto [id, n] : need[p])
                if (bank.count(p, id) < n) return false;
        }
        *this = {};
        hands = decks;
        trade = kind;
        wager = gold;
        opponent = actor;
        held = true;
        if constexpr (requires { bank.wagerLedger(); }) wagerLedger = bank.wagerLedger();
        for (int p = 0; p < 2; ++p)
            for (auto [id, n] : need[p]) {
                int taken = std::clamp(-bank.change(p, id, -n), 0, n);
                escrow[p][id] += taken;
                if (taken != n) {
                    settleSelection(bank, -1, 0);
                    return false;
                }
            }
        return true;
    }
};
struct OpponentRecord {
    unsigned wins = 0, losses = 0, draws = 0;
};
struct PlayerRecord {
    OpponentRecord competitive{};
    bool known = false, unavailable = false;
    unsigned restockAt = 0;
};
struct HoldTerms {
    unsigned rules = 0, trade = 1;
};
struct SavedDeck {
    std::uint32_t id = 0;
    std::string name;
    Hand cards{};
};
inline constexpr unsigned maxSavedDecks = 20;
inline bool validDeckName(std::string_view name) {
    if (name.empty() || name.size() > 48 || name.front() == ' ' || name.back() == ' ') return false;
    for (std::size_t i = 0; i < name.size();) {
        unsigned c = static_cast<unsigned char>(name[i++]);
        if (c < 32 || c == 127) return false;
        if (c < 128) continue;
        unsigned more = 0, minimum = 0;
        if (c >= 0xC2 && c <= 0xDF) {
            more = 1;
            minimum = 0x80;
            c &= 31;
        } else if (c >= 0xE0 && c <= 0xEF) {
            more = 2;
            minimum = 0x800;
            c &= 15;
        } else if (c >= 0xF0 && c <= 0xF4) {
            more = 3;
            minimum = 0x10000;
            c &= 7;
        } else
            return false;
        if (i + more > name.size()) return false;
        while (more--) {
            auto next = static_cast<unsigned char>(name[i++]);
            if ((next & 0xC0) != 0x80) return false;
            c = (c << 6) | (next & 63);
        }
        if (c < minimum || c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF)) return false;
    }
    return true;
}
struct InvitationDecision {
    unsigned until = 0;
    bool accepted = false;
};
struct ReputationRecord {
    unsigned wins = 0, quarters = 0;
};
struct TournamentReputation {
    // Keep earned credit after the event leaves the album's recent history.
    std::map<std::uint32_t, ReputationRecord> opponents;
    std::array<unsigned, 3> championships{};
    unsigned renownQuarters = 0;
};
struct MerchantStock {
    Stock stock, resale;
    unsigned restockAt = 0, generation = 0;
    int goldCredit = 0;
};
// 34 belongs to an unreleased branch with a different layout and is never read.
// 35 has 33's layout; what changed is that every hold's terms are stored.
inline constexpr unsigned collectionFormat = 35;
inline constexpr bool supportedCollectionFormat(unsigned version) {
    return version == 20 || version == 21 || (version >= 26 && version <= 33) || version == collectionFormat;
}
// Up to format 33 each hold began with terms of its own and a save stored only the
// holds that had changed. A save from then keeps the rest as they were.
struct LegacyHoldTerms {
    std::uint32_t hold;
    HoldTerms terms;
};
inline constexpr std::array<LegacyHoldTerms, 10> legacyHoldTerms{{{1, {Open, TradeOne}},
                                                                  {2, {Open | Same, TradeOne}},
                                                                  {3, {Open | Same | Plus, TradeAll}},
                                                                  {4, {Basic, TradeOne}},
                                                                  {5, {Open | Plus, TradeDiff}},
                                                                  {6, {ThreeOpen | Plus, TradeDirect}},
                                                                  {7, {Open | Affinity, TradeDirect}},
                                                                  {8, {Open | Legion, TradeDiff}},
                                                                  {9, {ThreeOpen | Same, TradeDiff}},
                                                                  {10, {ThreeOpen | Decimation, TradeOne}}}};
struct CollectionSave {
    ResidentState residents;
    std::map<std::uint32_t, std::uint32_t> loadedWorldRemap;
    // Missing identities remain in ledgers, but cannot enter a playable hand.
    std::map<CardID, std::string> missingCards;
    std::map<CardID, CardID> loadedCardRemap; // Per-load translation, never serialized.

    RuleCultureState culture;
    TournamentState tournaments;
    bool starter = false;
    Hand deck{};
    Contract contract;
    Stock player, discovered;
    std::map<std::uint32_t, Stock> opponents;
    std::map<std::uint32_t, BettingPurse> bettingPurses;
    std::map<std::uint32_t, MerchantStock> merchants;
    // One current offer per owning quest. A terminal offer retains its serial so
    // a delayed callback cannot complete or cancel the next offer in that slot.
    std::map<std::uint32_t, CardExchange> exchanges;
    int goldCredit = 0;
    unsigned encounteredRules = 0;
    std::map<std::uint32_t, PlayerRecord> players;
    std::map<std::uint32_t, HoldTerms> holds;
    bool developmentCardsGranted = false, developmentFoilsGranted = false;
    std::map<std::uint32_t, ReputationRecord> reputation;
    std::array<TournamentReputation, 10> tournamentReputation;
    std::set<std::uint32_t> deadPlayers;
    std::map<std::uint32_t, unsigned> childHolds;
    bool valdrRescued = false, erandurReady = false;
    std::set<std::uint32_t> accessBlocked;
    std::set<std::uint32_t> tournamentBlocked; // Rebuilt from current world state, not serialized.
    bool guildMember = false, brandSheiJailed = false, collegeMember = false;
    std::array<unsigned, 2> dealReveals{};
    std::vector<SavedDeck> decks;
    std::uint32_t activeDeck = 1, nextDeck = 2, economyRandom = 0;
    std::map<std::uint32_t, InvitationDecision> invitations;
    std::map<std::uint32_t, unsigned> encounterAfter;
};
inline bool storedCard(const CollectionSave& s, CardID id) {
    return cardIndex(id) >= 0 || s.missingCards.contains(baseCardID(id));
}
inline CardID remapSavedCard(const CollectionSave& s, CardID id) {
    if (baseCardID(id) < missingCardBase) return id;
    auto it = s.loadedCardRemap.find(baseCardID(id));
    return it == s.loadedCardRemap.end() ? 0 : it->second | (id & foilFlag);
}
inline bool merchantOwnsCard(const CollectionSave& s, CardID id) {
    id = baseCardID(id);
    for (const auto& [key, m] : s.merchants)
        for (const auto* stock : {&m.stock, &m.resale})
            if (count(*stock, id) || count(*stock, id | foilFlag)) return true;
    return false;
}
inline void ensureSavedDecks(CollectionSave& s) {
    if (s.decks.empty()) {
        s.decks.push_back({1, "Deck 1", s.deck});
        s.activeDeck = 1;
        s.nextDeck = 2;
    }
}
inline void saveActiveDeck(CollectionSave& s) {
    ensureSavedDecks(s);
    for (auto& d : s.decks)
        if (d.id == s.activeDeck) {
            d.cards = s.deck;
            return;
        }
}
inline void retainOwnedDecks(CollectionSave& s) {
    retainOwnedDeck(s.deck, s.player);
    for (auto& d : s.decks) retainOwnedDeck(d.cards, s.player);
    saveActiveDeck(s);
}
inline int deckCopiesNeeded(const CollectionSave& s, CardID id) {
    int n = std::count(s.deck.begin(), s.deck.end(), id);
    for (const auto& d : s.decks) n = std::max(n, static_cast<int>(std::count(d.cards.begin(), d.cards.end(), id)));
    return n;
}
inline bool manageDeck(CollectionSave& s, std::string_view action, unsigned id, std::string name = {}) {
    if (s.contract.pending() || s.goldCredit) return false;
    ensureSavedDecks(s);
    auto it = std::find_if(s.decks.begin(), s.decks.end(), [&](const auto& d) { return d.id == id; });
    if (action == "new" || action == "copy") {
        if (!validDeckName(name) || s.decks.size() >= maxSavedDecks || s.nextDeck == 0 || s.nextDeck == UINT32_MAX)
            return false;
        if (action == "copy" && it == s.decks.end()) return false;
        const Hand hand = action == "copy" ? it->cards : Hand{};
        s.activeDeck = s.nextDeck++;
        s.deck = hand;
        s.decks.push_back({s.activeDeck, std::move(name), hand});
        return true;
    }
    if (it == s.decks.end()) return false;
    if (action == "select") {
        s.activeDeck = id;
        s.deck = it->cards;
        return true;
    }
    if (action == "rename") {
        if (!validDeckName(name)) return false;
        it->name = std::move(name);
        return true;
    }
    if (action == "delete") {
        if (s.decks.size() == 1) return false;
        s.decks.erase(it);
        if (s.activeDeck == id) {
            s.activeDeck = s.decks.front().id;
            s.deck = s.decks.front().cards;
        }
        return true;
    }
    return false;
}
inline void retainDealVisibility(CollectionSave& save, Match& match) {
    if (!(match.rules & ThreeOpen)) return;
    if (save.dealReveals == std::array<unsigned, 2>{})
        save.dealReveals = match.reveals;
    else
        match.reveals = save.dealReveals;
}
template <class Remap> bool remapWorldState(CollectionSave& s, Remap remap) {
    bool ok = true;
    auto id = [&](auto& v) {
        if (v) {
            auto mapped = remap(v);
            if (!mapped)
                ok = false;
            else
                v = mapped;
        }
    };
    auto map = [&](auto& values) {
        auto old = std::move(values);
        values = {};
        for (auto& [key, value] : old) {
            auto target = key;
            id(target);
            if (!values.emplace(target, std::move(value)).second) ok = false;
        }
    };
    auto set = [&](auto& values) {
        auto old = std::move(values);
        values = {};
        for (auto value : old) {
            id(value);
            if (!values.insert(value).second) ok = false;
        }
    };
    id(s.contract.opponent);
    id(s.contract.wagerLedger);
    map(s.opponents);
    map(s.bettingPurses);
    map(s.merchants);
    map(s.players);
    map(s.childHolds);
    map(s.reputation);
    map(s.invitations);
    map(s.encounterAfter);
    set(s.deadPlayers);
    set(s.accessBlocked);
    set(s.tournamentBlocked);
    for (auto& r : s.tournamentReputation) map(r.opponents);
    map(s.tournaments.npcGold);
    for (auto& e : s.tournaments.events)
        for (auto& base : e.bracket)
            if (base != tournamentPlayer) id(base);
    for (auto& base : s.culture.asked) id(base);
    id(s.culture.pending.opponent);
    for (auto& [hold, r] : s.culture.regions) id(r.offer.opponent);
    map(s.residents.profiles);
    for (auto& [base, p] : s.residents.profiles) id(p.reference);
    map(s.exchanges);
    for (auto& [owner, e] : s.exchanges) {
        id(e.collector);
        id(e.ledger);
    }
    return ok;
}
inline std::vector<std::uint32_t> encodeCollection(const CollectionSave& s) {
    std::map<CardID, std::string> identities;
    auto keep = [&](CardID id) {
        auto it = s.missingCards.find(baseCardID(id));
        if (it != s.missingCards.end()) identities.emplace(*it);
    };
    auto keepStock = [&](const Stock& stock) {
        for (auto [id, n] : stock) keep(id);
    };
    for (auto id : s.deck) keep(id);
    for (const auto& d : s.decks)
        for (auto id : d.cards) keep(id);
    for (const auto& hand : s.contract.hands)
        for (auto id : hand) keep(id);
    for (const auto* stocks : {&s.contract.escrow, &s.contract.credits})
        for (const auto& stock : *stocks) keepStock(stock);
    keepStock(s.player);
    keepStock(s.discovered);
    for (const auto& [id, stock] : s.opponents) keepStock(stock);
    for (const auto& [id, m] : s.merchants) {
        keepStock(m.stock);
        keepStock(m.resale);
    }
    for (auto id : s.tournaments.trophies) keep(id);
    for (const auto& e : s.tournaments.events) keep(e.trophy);
    for (const auto& [base, p] : s.residents.profiles)
        for (auto id : p.starting) keep(id);
    for (const auto& [owner, e] : s.exchanges) {
        keep(e.requested);
        if (e.reward) keep(e.reward);
    }
    for (const auto& [key, id] : expansionKeys) identities[id] = key;
    std::vector<std::uint32_t> out{static_cast<unsigned>(worldForms().size())};
    for (const auto& [id, form] : worldForms()) {
        out.push_back(id);
        writeIdentityText(out, form.plugin);
        out.push_back(form.local);
    }
    out.push_back(static_cast<unsigned>(identities.size()));
    for (const auto& [id, key] : identities) {
        out.push_back(id);
        out.push_back(static_cast<unsigned>(key.size()));
        for (unsigned char c : key) out.push_back(c);
    }
    out.push_back(static_cast<unsigned>(s.starter));
    out.insert(out.end(), s.deck.begin(), s.deck.end());
    const auto& c = s.contract;
    for (auto n : {static_cast<unsigned>(c.held), static_cast<unsigned>(c.paying), static_cast<unsigned>(c.wager),
                   static_cast<unsigned>(c.outcome + 2), c.opponent})
        out.push_back(n);
    for (auto hand : c.hands) out.insert(out.end(), hand.begin(), hand.end());
    for (auto stocks : {c.escrow, c.credits})
        for (const auto& stock : stocks) {
            out.push_back(static_cast<unsigned>(stock.size()));
            for (auto [id, n] : stock) {
                out.push_back(id);
                out.push_back(static_cast<unsigned>(n));
            }
        }
    auto stock = [&](const Stock& entries) {
        out.push_back(static_cast<unsigned>(entries.size()));
        for (auto [id, n] : entries) {
            out.push_back(id);
            out.push_back(static_cast<unsigned>(n));
        }
    };
    stock(s.player);
    stock(s.discovered);
    out.push_back(static_cast<unsigned>(s.opponents.size()));
    for (auto& [actor, entries] : s.opponents) {
        out.push_back(actor);
        stock(entries);
    }
    out.push_back(static_cast<std::uint32_t>(s.goldCredit + 1000000));
    out.push_back(s.encounteredRules);

    out.push_back(static_cast<unsigned>(s.players.size()));
    for (const auto& [id, p] : s.players) {
        out.push_back(id);
        for (auto r : {p.competitive}) {
            out.push_back(r.wins);
            out.push_back(r.losses);
            out.push_back(r.draws);
        }
        out.push_back(unsigned(p.known) | (unsigned(p.unavailable) << 1));
        out.push_back(p.restockAt);
    }
    out.push_back(static_cast<unsigned>(s.holds.size()));
    for (auto [id, h] : s.holds) {
        out.push_back(id);
        out.push_back(h.rules);
        out.push_back(h.trade);
    }

    out.push_back(s.developmentCardsGranted);
    out.push_back(0); // Retired level-at-victory flags; keep the save layout stable.

    out.push_back(s.valdrRescued);
    out.push_back(0); // Retired local-win flags.
    out.push_back(static_cast<unsigned>(s.reputation.size()));
    for (auto [id, r] : s.reputation) {
        out.push_back(id);
        out.push_back(r.wins);
        out.push_back(r.quarters);
    }
    out.push_back(static_cast<unsigned>(s.deadPlayers.size()));
    for (auto id : s.deadPlayers) out.push_back(id);
    out.push_back(static_cast<unsigned>(s.childHolds.size()));
    for (auto [id, hold] : s.childHolds) {
        out.push_back(id);
        out.push_back(hold);
    }

    for (auto n : {c.rule(), c.selected, unsigned(c.completed), unsigned(c.forfeited), unsigned(c.finalScore[0]),
                   unsigned(c.finalScore[1])})
        out.push_back(n);
    for (auto owner : c.finalOwners) out.push_back(owner);

    out.push_back(s.erandurReady);
    out.push_back(s.dealReveals[0]);
    out.push_back(s.dealReveals[1]);
    out.push_back(s.collegeMember);
    out.push_back(s.guildMember);
    out.push_back(s.brandSheiJailed);

    auto copy = s;
    ensureSavedDecks(copy);
    saveActiveDeck(copy);
    out.push_back(copy.activeDeck);
    out.push_back(copy.nextDeck);
    out.push_back(static_cast<unsigned>(copy.decks.size()));
    for (const auto& d : copy.decks) {
        out.push_back(d.id);
        out.push_back(static_cast<unsigned>(d.name.size()));
        for (unsigned char c : d.name) out.push_back(c);
        out.insert(out.end(), d.cards.begin(), d.cards.end());
    }

    out.push_back(s.economyRandom);
    out.push_back(s.developmentFoilsGranted);

    out.push_back(static_cast<unsigned>(s.invitations.size()));
    for (auto [id, d] : s.invitations) {
        out.push_back(id);
        out.push_back(d.until);
        out.push_back(d.accepted);
    }
    out.push_back(static_cast<unsigned>(s.encounterAfter.size()));
    for (auto [id, hour] : s.encounterAfter) {
        out.push_back(id);
        out.push_back(hour);
    }
    out.push_back(0); // Retired hold-wide approach cooldowns.

    encodeRuleCulture(out, s.culture);
    encodeTournaments(out, s.tournaments);
    for (const auto& r : s.tournamentReputation) {
        out.push_back(r.opponents.size());
        for (auto [id, p] : r.opponents) {
            out.push_back(id);
            out.push_back(p.wins);
            out.push_back(p.quarters);
        }
        out.insert(out.end(), r.championships.begin(), r.championships.end());
        out.push_back(r.renownQuarters);
    }
    out.push_back(s.merchants.size());
    for (const auto& [key, m] : s.merchants) {
        out.push_back(key);
        stock(m.stock);
        stock(m.resale);
        out.push_back(m.restockAt);
        out.push_back(m.generation);
        out.push_back(m.goldCredit);
    }
    encodeResidents(out, s.residents);
    encodeRegionalCalendars(out, s.culture);
    out.push_back(c.wagerLedger);
    out.push_back(s.bettingPurses.size());
    for (const auto& [id, p] : s.bettingPurses) {
        out.push_back(id);
        out.push_back(p.gold);
        out.push_back(p.restockAt);
    }
    out.push_back(s.exchanges.size());
    for (const auto& [owner, e] : s.exchanges)
        out.insert(out.end(),
                   {owner, e.serial, e.collector, e.ledger, e.requested, e.reward, e.gold, unsigned(e.status)});
    return out;
}
inline bool decodeCollection(const std::vector<std::uint32_t>& in, CollectionSave& saved,
                             unsigned version = collectionFormat) {
    if (!supportedCollectionFormat(version)) return false;
    const bool legacy = version == 20;
    CollectionSave s;
    std::size_t at = 0;
    bool ok = true;
    auto get = [&]() {
        if (at >= in.size()) {
            ok = false;
            return 0u;
        }
        return in[at++];
    };
    auto boolean = [&]() {
        auto v = get();
        if (v > 1) ok = false;
        return v != 0;
    };
    auto discardMap = [&](unsigned maximum) {
        const auto n = get();
        if (n > 8192) return false;
        std::set<std::uint32_t> ids;
        for (unsigned i = 0; i < n; ++i) {
            const auto id = get(), value = get();
            if (!id || value > maximum || !ids.insert(id).second) return false;
        }
        return ok;
    };
    if (version >= 30) {
        const auto n = get();
        if (n > worldIdentityLimit - worldIdentityBase) return false;
        std::set<std::uint32_t> targets;
        for (unsigned i = 0; i < n; ++i) {
            const auto old = get();
            WorldForm f;
            if (!virtualWorldID(old) || s.loadedWorldRemap.contains(old) || !readIdentityText(get, f.plugin, 240))
                return false;
            f.local = get();
            const auto target = worldFormID(f);
            if (!target || !targets.insert(target).second) return false;
            s.loadedWorldRemap[old] = target;
        }
    }
    if (version >= 29) {
        auto n = get();
        if (n > in.size() / 5) return false; // Every identity needs at least id, length and a:b.
        std::set<std::string> keys;
        CardID missing = missingCardBase;
        for (unsigned i = 0; i < n; ++i) {
            const auto id = get(), length = get();
            if (id < missingCardBase || id >= foilFlag || length > 129 || s.loadedCardRemap.contains(id)) return false;
            std::string key;
            for (unsigned j = 0; j < length; ++j) {
                auto c = get();
                if (c > 127) return false;
                key += static_cast<char>(c);
            }
            if (!validExpansionKey(key) || !keys.insert(key).second) return false;
            auto target = expansionCardID(key);
            if (!target) {
                target = missing++;
                s.missingCards[target] = std::move(key);
            }
            s.loadedCardRemap[id] = target;
        }
    }
    auto card = [&]() {
        const auto old = get(), mapped = remapSavedCard(s, old);
        if (old && !mapped) ok = false;
        return mapped;
    };
    auto valid = [&](CardID id) { return storedCard(s, id); };
    s.starter = boolean();
    for (auto& id : s.deck) {
        id = card();
        if (id && !valid(id)) ok = false;
    }
    auto& c = s.contract;
    c.held = boolean();
    c.paying = boolean();
    c.wager = static_cast<int>(get());
    c.outcome = static_cast<int>(get()) - 2;
    c.opponent = get();
    if (c.wager < 0 || c.wager > maximumWager || c.outcome < -2 || c.outcome > 1 || (c.held && c.paying) ||
        ((c.held || c.paying) && !c.opponent))
        ok = false;
    for (auto& hand : c.hands)
        for (auto& id : hand) {
            id = card();
            if ((id || c.pending()) && !valid(id)) ok = false;
        }
    for (auto* stocks : {&c.escrow, &c.credits})
        for (auto& stock : *stocks) {
            auto size = get();
            if (size > 21) return false;
            for (unsigned i = 0; i < size; ++i) {
                auto id = card();
                auto n = get();
                if ((id && !valid(id)) || n > (id ? 10u : unsigned(maximumWager * 2)) || stock.contains(id)) ok = false;
                stock[id] = static_cast<int>(n);
            }
        }
    auto stock = [&](Stock& entries) {
        auto size = get();
        if (size > (baseCards.size() + s.loadedCardRemap.size()) * 2) {
            ok = false;
            return;
        }
        for (unsigned i = 0; i < size; ++i) {
            auto id = card(), n = get();
            if (!valid(id) || n > 1000000 || entries.contains(id)) ok = false;
            entries[id] = static_cast<int>(n);
        }
    };
    stock(s.player);
    stock(s.discovered);
    auto actors = get();
    if (actors > 8192) return false;
    for (unsigned i = 0; i < actors; ++i) {
        auto actor = get();
        if (!actor || s.opponents.contains(actor)) return false;
        stock(s.opponents[actor]);
    }
    if (legacy) {
        auto n = get();
        if (n > 8192) return false;
        for (unsigned i = 0; i < n; ++i) {
            get();
            Stock discarded;
            stock(discarded);
            get();
            get();
        }
    }
    auto credit = get();
    if (credit > 2000000) return false;
    s.goldCredit = static_cast<int>(credit) - 1000000;

    if (legacy) boolean();
    s.encounteredRules = get();
    if (legacy) {
        boolean();
        get();
    }
    if (s.encounteredRules & ~RuleMask) return false;

    auto size = get();
    if (size > 8192) return false;
    for (unsigned i = 0; i < size; ++i) {
        auto id = get();
        if (!id || s.players.contains(id)) return false;
        auto& p = s.players[id];
        for (auto* r : {&p.competitive}) {
            r->wins = get();
            r->losses = get();
            r->draws = get();
            if (r->wins > 1000000 || r->losses > 1000000 || r->draws > 1000000) return false;
        }
        auto flags = get();
        if (flags & ~3u) return false;
        p.known = flags & 1;
        p.unavailable = flags & 2;
        p.restockAt = get();
        if (p.restockAt > 100000000) return false;
    }
    if (legacy) {
        size = get();
        if (size > 8192) return false;
        for (unsigned i = 0; i < size; ++i) {
            get();
            get();
            get();
        }
    }
    size = get();
    if (size > 64) return false;
    for (unsigned i = 0; i < size; ++i) {
        auto id = get();
        if (!id || s.holds.contains(id)) return false;
        auto& h = s.holds[id];
        h.rules = get();
        h.trade = get();
        if (!validRules(h.rules) || h.trade > 4) return false;
    }

    s.developmentCardsGranted = boolean();

    if (legacy) {
        boolean();
        get();
        get();
        get();
        get();
    }
    if (!discardMap(127)) return false;

    s.valdrRescued = boolean();
    if (!discardMap(63)) return false;
    size = get();
    if (size > 8192) return false;
    for (unsigned i = 0; i < size; ++i) {
        auto id = get(), wins = get(), quarters = get();
        if (!id || !wins || wins > 1000000 || !quarters || quarters > 8 * wins + 40 || s.reputation.contains(id))
            return false;
        s.reputation[id] = {wins, quarters};
    }
    size = get();
    if (size > 8192) return false;
    for (unsigned i = 0; i < size; ++i) {
        auto id = get();
        if (!id || !s.deadPlayers.insert(id).second) return false;
    }
    if (legacy) {
        size = get();
        if (size > 64) return false;
        for (unsigned i = 0; i < size; ++i)
            for (unsigned j = 0; j < 5; ++j) get();
    }
    size = get();
    if (size > 8192) return false;
    for (unsigned i = 0; i < size; ++i) {
        auto id = get(), hold = get();
        if (!id || hold > 64 || s.childHolds.contains(id)) return false;
        s.childHolds[id] = hold;
    }

    c.trade = get();
    c.selected = get();
    c.completed = boolean();
    c.forfeited = boolean();
    c.finalScore = {static_cast<int>(get()), static_cast<int>(get())};
    for (auto& owner : c.finalOwners) {
        owner = get();
        if (owner < 0 || owner > 1) ok = false;
    }
    if (c.trade > TradeAll || (c.selected & ~31u) || c.finalScore[0] < 0 || c.finalScore[0] > 10 ||
        c.finalScore[1] != 10 - c.finalScore[0] || (c.forfeited && !c.completed))
        ok = false;
    if (c.completed) {
        int n = std::count(c.finalOwners.begin(), c.finalOwners.end(), 0);
        if (n != c.finalScore[0] || c.outcome != (n == 5 ? -1 : n > 5 ? 0 : 1)) ok = false;
    }
    if (c.held && c.trade > TradeOne && c.outcome != -2 && !c.completed) ok = false;
    s.erandurReady = boolean();
    if (legacy) {
        size = get();
        if (size > 64) return false;
        for (unsigned i = 0; i < size; ++i)
            for (unsigned j = 0; j < 5; ++j) get();
    }

    if (c.held) {
        for (int p = 0; p < 2; ++p) {
            Stock expected;
            if (c.rule())
                for (auto id : c.hands[p]) ++expected[id];
            if (c.wager) expected[0] = c.wager;
            for (auto [id, n] : expected)
                if (count(c.escrow[p], id) != n) ok = false;
            for (auto [id, n] : c.escrow[p])
                if (n != count(expected, id)) ok = false;
            if (!c.credits[p].empty()) ok = false;
        }
    }
    for (auto& mask : s.dealReveals) mask = get();
    if (s.dealReveals != std::array<unsigned, 2>{})
        for (auto mask : s.dealReveals)
            if ((mask & ~31u) || std::popcount(mask) != 3) ok = false;
    s.collegeMember = boolean();
    s.guildMember = boolean();
    s.brandSheiJailed = boolean();

    s.activeDeck = get();
    s.nextDeck = get();
    size = get();
    if (size < 1 || size > maxSavedDecks || !s.nextDeck) return false;
    std::set<unsigned> ids;
    bool active = false;
    for (unsigned n = 0; n < size; ++n) {
        SavedDeck d;
        d.id = get();
        auto length = get();
        if (!d.id || d.id >= s.nextDeck || !ids.insert(d.id).second || length > 48) return false;
        for (unsigned j = 0; j < length; ++j) {
            auto c = get();
            if (c > 255) return false;
            d.name += static_cast<char>(c);
        }
        if (!validDeckName(d.name)) return false;
        Stock copies;
        for (auto& id : d.cards) {
            id = card();
            if (id &&
                (!valid(id) || ++copies[baseCardID(id)] > (baseCardID(id) >= missingCardBase ? 2 : deckLimit(id))))
                return false;
        }
        if (d.id == s.activeDeck) {
            active = true;
            if (d.cards != s.deck) return false;
        }
        s.decks.push_back(std::move(d));
    }
    if (!active) return false;

    s.economyRandom = get();
    s.developmentFoilsGranted = boolean();

    if (legacy) boolean();
    auto n = get();
    if (n > 8192) return false;
    for (unsigned i = 0; i < n; ++i) {
        auto id = get(), until = get();
        bool accepted = boolean();
        if (!id || until > 100000000 || s.invitations.contains(id)) return false;
        s.invitations[id] = {until, accepted};
    }
    n = get();
    if (n > 8192) return false;
    for (unsigned i = 0; i < n; ++i) {
        auto id = get(), hour = get();
        if (!id || hour > 100000000 || s.encounterAfter.contains(id)) return false;
        s.encounterAfter[id] = hour;
    }
    if (!discardMap(100000000)) return false;

    if (!decodeRuleCulture(get, s.culture, version < 27)) return false;
    if (version >= 22 && !decodeTournaments(
                             get, s.tournaments,
                             [&](unsigned id) {
                                 auto mapped = remapSavedCard(s, id);
                                 return mapped && valid(mapped);
                             },
                             [](unsigned rules) { return validRules(rules); }, version))
        return false;
    if (version >= 29) {
        std::set<CardID> mapped;
        for (auto id : s.tournaments.trophies) mapped.insert(remapSavedCard(s, id));
        s.tournaments.trophies = std::move(mapped);
        for (auto& e : s.tournaments.events)
            if (e.trophy) e.trophy = remapSavedCard(s, e.trophy);
    }
    if (version >= 26)
        for (auto& r : s.tournamentReputation) {
            auto count = get();
            if (count > 8192) return false;
            for (unsigned i = 0; i < count; ++i) {
                auto id = get(), wins = get(), quarters = get();
                if (!id || !wins || wins > 1000000 || !quarters || quarters > 8 * wins + 40 || r.opponents.contains(id))
                    return false;
                r.opponents[id] = {wins, quarters};
            }
            for (auto& wins : r.championships) {
                wins = get();
                if (wins > 1000000) return false;
            }
            r.renownQuarters = get();
            if (r.renownQuarters > 1000000) return false;
        }
    if (version >= 28) {
        const auto n = get();
        if (n > 8192) return false;
        for (unsigned i = 0; i < n; ++i) {
            const auto key = get();
            if (!key || s.merchants.contains(key)) return false;
            auto& m = s.merchants[key];
            stock(m.stock);
            stock(m.resale);
            m.restockAt = get();
            m.generation = get();
            const auto credit = get();
            if (m.restockAt > 100000000 || !m.generation || credit > 1000000) return false;
            m.goldCredit = int(credit);
        }
    }
    if (version >= 30) {
        if (!decodeResidents(get, card, s.residents)) return false;
    }
    if (version >= 31 && !decodeRegionalCalendars(get, s.culture, version == 31 ? 14 : ruleFlags.size())) return false;
    if (version >= 32) {
        c.wagerLedger = get();
        const auto n = get();
        if (n > 8192) return false;
        for (unsigned i = 0; i < n; ++i) {
            const auto id = get(), gold = get(), next = get();
            if (!id || gold > maximumBettingGold || !next || next > 100000072 || s.bettingPurses.contains(id))
                return false;
            s.bettingPurses[id] = {static_cast<int>(gold), next};
        }
        if (c.wagerLedger && c.pending() && c.wager && !s.bettingPurses.contains(c.wagerLedger)) return false;
    }
    if (version >= 33) {
        const auto n = get();
        if (n > maximumExchanges) return false;
        for (unsigned i = 0; i < n; ++i) {
            const auto owner = get();
            CardExchange e;
            e.serial = get();
            e.collector = get();
            e.ledger = get();
            e.requested = card();
            e.reward = card();
            e.gold = get();
            const auto state = get();
            if (!owner || s.exchanges.contains(owner) || !e.serial || e.serial > INT32_MAX || !e.collector ||
                !e.ledger || !valid(e.requested) || isFoil(e.requested) ||
                (e.reward && (!valid(e.reward) || isFoil(e.reward) || e.reward == e.requested)) ||
                (!e.reward && !e.gold) || (e.reward && e.gold) || e.gold > maximumExchangeGold || state < 1 ||
                state > 4)
                return false;
            e.status = ExchangeStatus(state);
            s.exchanges.emplace(owner, e);
        }
    }
    if (version >= 30 && !remapWorldState(s, [&](auto id) {
            auto it = s.loadedWorldRemap.find(id);
            return it != s.loadedWorldRemap.end() ? it->second : virtualWorldID(id) ? 0 : id;
        }))
        return false;
    if (!ok || at != in.size()) return false;
    if (version < 35)
        for (const auto& legacy : legacyHoldTerms) s.holds.try_emplace(legacy.hold, legacy.terms);
    saved = std::move(s);
    return true;
}
}
