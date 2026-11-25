// Buying and selling cards with a merchant.
#include "PluginState.h"

namespace campaign {
bool openShop(RE::Actor* actor) {
    shop = {};
    auto container = merchantContainer(actor);
    if (!available() || !hasAlbum() || !container || saved.contract.pending() || ttcg::pendingTournamentFoils(saved))
        return false;
    const auto key = persistentID(container);
    if (!key || (!saved.merchants.contains(key) && saved.merchants.size() >= 1024)) return false;
    shop.key = key;
    shop.specialist = ttcg::specialistDealer(persistentID(actor->GetActorBase()));
    auto& m = saved.merchants[key];
    ShopBank bank(key);
    ttcg::recoverShop(saved, m, bank);
    const unsigned maxTier = shop.specialist ? ttcg::specialistMaxTier(ttcg::maxLocalReputationRank(saved)) : 7u;
    ttcg::refreshShop(m, key, gameHour(), actorHold(actor), shop.specialist, maxTier);
    if (saved.goldCredit || m.goldCredit)
        shop.notice = ttcg::shopMessage(ttcg::ShopResult::Pending);
    else if (shop.specialist && maxTier < 7)
        shop.notice = maxTier < 5 ? "Reach Recognized reputation to unlock specialist Tiers IV–V."
                                  : "Reach Respected reputation to unlock specialist Tiers VI–VII.";
    return true;
}
bool shopAvailable(RE::Actor* actor) {
    return shop.key && available() && hasAlbum() && persistentID(merchantContainer(actor)) == shop.key &&
           saved.merchants.contains(shop.key);
}
std::string shopJson(RE::Actor* actor) {
    if (!shop.key || !saved.merchants.contains(shop.key)) return "null";
    ShopBank bank(shop.key);
    const auto& m = saved.merchants.at(shop.key);
    const unsigned maxTier = shop.specialist ? ttcg::specialistMaxTier(ttcg::maxLocalReputationRank(saved)) : 7u;
    const auto featured =
        shop.specialist ? ttcg::specialistFeaturedCard(shop.key, m.generation, actorHold(actor), maxTier) : 0u;
    return ttcg::shopJson(saved, m, shop.visit, actor ? actor->GetName() : "Merchant", shop.specialist, bank.count(0),
                          bank.count(1), shop.notice, featured);
}
void closeShop() {
    if (shop.key && saved.merchants.contains(shop.key)) {
        ShopBank bank(shop.key);
        ttcg::recoverShop(saved, saved.merchants.at(shop.key), bank);
    }
    shop = {};
}
bool shopCommand(RE::Actor* actor, std::istringstream& input) {
    std::string action, extra;
    int index = -1, quantity = 0, confirm = 0;
    if (!(input >> action >> index >> quantity >> confirm) || (input >> extra) || !shopAvailable(actor) || index < 0 ||
        index >= int(ttcg::cards.size() * 2) || confirm < 0 || confirm > 1)
        return false;
    if (action != "buy" && action != "sell" && action != "buyback") return false;
    auto& m = saved.merchants.at(shop.key);
    ShopBank bank(shop.key);
    // Recovered payments are published before accepting a new transaction.
    if (saved.goldCredit || m.goldCredit) {
        ttcg::recoverShop(saved, m, bank);
        shop.notice = saved.goldCredit || m.goldCredit ? ttcg::shopMessage(ttcg::ShopResult::Pending)
                                                       : "Payment completed. You can trade again.";
        return true;
    }
    const auto result = ttcg::tradeCard(saved, m, shop.visit, bank,
                                        action == "sell"      ? ttcg::ShopAction::Sell
                                        : action == "buyback" ? ttcg::ShopAction::Buyback
                                                              : ttcg::ShopAction::Buy,
                                        ttcg::displayCardID(index), quantity, confirm);
    shop.notice = ttcg::shopMessage(result);
    if (result == ttcg::ShopResult::Done) {
        tessera_plugin::playSfx(action == "sell" ? "shop_sell" : "shop_buy");
        shop.notice = (action == "sell"      ? "Sold "
                       : action == "buyback" ? "Bought back "
                                             : "Bought ") +
                      std::string(ttcg::cards[index % ttcg::cards.size()].name);
        if (quantity > 1) shop.notice += " ×" + std::to_string(quantity);
        shop.notice += '.';
        if (saved.goldCredit || m.goldCredit) shop.notice += " Payment is pending.";
    }
    return true;
}
}
