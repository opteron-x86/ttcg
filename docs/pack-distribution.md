# Albums and packs

Buy an album through a general-goods merchant's dialogue for 100 gold. The purchase includes eight starter cards and a five-card deck. The album is weightless and opens the collection; F7 opens it too.

General-goods merchants sell packs through normal barter. Each restock has a 33% chance of stocking none and equal chances of stocking one or two. Packs have a base value of 200 gold; Skyrim's barter prices apply. A merchant's normal restock controls when packs appear.

Packs reach merchant chests through [SkyPatcher](https://www.nexusmods.com/skyrimspecialedition/mods/106659). Main includes `SKSE/Plugins/SkyPatcher/container/Tessera TCG/Tessera TCG.esp.ini`, which lists the chests of the general-goods merchants in Skyrim and its DLC. Without SkyPatcher no merchant stocks packs, and Settings > Gameplay says so.

Tessera recognizes general-goods service factions by the goods they buy, so mod-added merchants sell albums. A mod-added merchant stocks packs when its chest has a SkyPatcher line, in that file or in a container file named after the merchant's plugin (`MyMerchants.esp.ini`):

```ini
filterByContainers=MyMerchants.esp|801:addToContainers=Tessera TCG.esp|880~1
```

`tools/build-skypatcher-packs.py` rebuilds the list from the official masters.

Album merchants also [buy and sell individual cards](card-trading.md).
