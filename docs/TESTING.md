# Testing

`ctest --preset native` runs gameplay, collection, save, trading, tournament, record, interface and packaging tests. The interface tests exercise production screens with generated game snapshots.

`python tools/test-windows.py --build build/windows --output build/test-results` checks DLL metadata, SKSE queries, the collection API, menu object lifetimes and DirectX state restoration. Logs and a JSON report are written to the output directory.

## In Skyrim

Test with an ordinary play save and a separate development save:

- Load a save made before installing Tessera. Die and let the game reload at least three times, then manually reload without dying. Repeat after visiting a general-goods merchant; with SkyPatcher installed, check that packs appear and an album can be purchased. Without SkyPatcher, Settings > Gameplay says merchants have no packs. Run this on Skyrim 1.7.104 as well as 1.6.1170.
- Load an older Tessera save with merchant albums still in inventory. Confirm those albums are removed, other stock remains, and packs return at the normal merchant restock.
- Buy an album, open it, change decks and reload the save.
- Start and finish a match, inspect cards, settle the result and resume an interrupted game.
- Buy and sell cards, use buyback and open both pack types.
- Enter a tournament, complete a pairing, receive prizes and reload.
- Navigate with mouse, keyboard and a controller. Close the interface during each type of interaction.
- Check themes, text and card art at your usual resolution.

For collection recovery, use a separate development save and retain a copy before deletion:

- Grant normal cards and foils, include expansion cards in multiple decks, then remove an expansion and reload. Cancel **Settings > Gameplay > Remove unavailable cards** once, then confirm it. Installed cards remain; unavailable ownership, discovery marks and deck slots disappear. Save, reload and reinstall the expansion: removed copies stay gone.
- With `[Development] Enabled=1`, cancel **Settings > Developer > Clear collection** once, then confirm it. All card copies, discoveries and deck slots disappear. Album access, gold, unopened packs, deck names, opponents and progress remain. Save and reload; automatic grants stay disabled and starter cards do not reappear. Acquire a new card and check the album and collection API.
- Disable development mode and restart: the Developer section disappears, while missing-expansion cleanup remains available. Verify recovery is blocked during interrupted matches, unsettled trades, active tournaments and pending foil rewards. A failed INI write must leave the collection intact.
- Build up match records, reputation, changed regional rules, extra decks, tournaments, buyback stock and manually added players. Cancel **Reset Tessera** once, then confirm. The album remains with eight starter cards and one starter deck; the previous progress is gone. Carried packs and old courier invitations are removed, while Skyrim gold, unrelated items, stored packs and interface preferences remain. Card exchange quests receive cancellation. Reopen, save and reload: defaults and starter cards persist without duplicates, and new collecting, trading and tournaments work normally.
- Try a full reset while a merchant payment, tournament pack delivery or courier request is pending; the reset must wait. Verify old UI commands, queued card grants, exchange completions and courier acknowledgements cannot restore pre-reset progress.

With a physical controller (the automated tests drive the same input path, but not a real pad):

- D-pad and left stick move focus on every page, to the control in the direction pressed: up and down the board's columns and the hand, from the deck grid to the slots, from the shop's card to Buy or Sell. A selects; B goes back once per press and never closes Tessera while a list is open, a slider is being adjusted or a card is being dragged.
- Every page opens with something focused; after a tab change, a played card or a closed dialog, the focus is back on the page.
- Skyrim's cursor is hidden while the pad is in use and returns when the mouse moves. The right stick scrolls long lists and pages.
- In the inspector the right stick turns the card.
- LB and RB step through the album's tabs and the shop's Buy, Sell and Buy back.
- Choose a custom control colour with the swatches, and a foil upgrade from the grid, without touching the mouse.
- The prompts show pad glyphs while the pad is in use and switch back on a key press or mouse movement.
- In the lobby, move from the first deck card to the others, the rules and Play, with the D-pad and with the left stick, and after opening and closing a card with A.
- Repeat the match, deck and shop checks above with keyboard and mouse only.

When a press goes somewhere unexpected, set `[Diagnostics] Enabled=1`, restart, repeat it and send `TTCG.log`. Lines beginning `Native UI pad:` record each press and release, the left stick's direction and where the focus went.

The established gameplay test runtime is Skyrim SE 1.6.1170 under Linux/Proton. The DLL enables SE, AE and VR; the automated loader checks cover their declarations. In-game validation on other runtimes and VR remains to be recorded here.

## Interface

Desktop previews, the native tests and the Wine probes do not replace these checks. Record the runtime, resolution, input device and any UI or icon mods with the results.

- Skins: switch between every skin in **Settings > Appearance**, Tessera included. Check the album, lobby, match and a result dialog at the normal play resolution. On Tessera the green ground shows no bands, and dialogs have the gold outline and corner tiles.
- First run: with `Theme` removed from `TTCG.ini` and one of Oathvein, Norden, Edge, Untarnished, Dear Diary or Dear Diary Dark Mode installed, Tessera opens with that skin; with none, Skyrim.
- Card face: in Appearance, default fonts and colours follow the skin. Switch between Medallions, Borderless and Printed: nameplate, shadow and stroke controls belong to Borderless; the other two show border controls with the control marker. A font or colour chosen by hand survives a skin change and a restart.
- Capture preview: with a card chosen, pointing at a square marks the cards it would take. Turn it off in **Settings > Gameplay** and the marks are gone.
- Blur: the scene blurs only while Tessera is open. Check repeated opening and closing, after card inspection, match setup and results, paused and unpaused, and after a forced close and a save reload.
- Complete a match, settle the trade, open packs and receive a tournament reward. Cards, board and result summaries must not obstruct selection or settlement.

## Merchant inventory crash isolation

Tessera no longer changes merchant chests. SkyPatcher adds the pack roll to the chests listed in `SKSE/Plugins/SkyPatcher/container/Tessera TCG/Tessera TCG.esp.ini`, and `TTCG.log` says on the first load how many general-goods chests carry it: `Card packs: N of M general-goods chest bases stock them`.

Ask for this line, SkyPatcher's version and any crash log with a crash report. To take packs out of the picture, delete the SkyPatcher file above (or set `iEnableContainerPatching=0` in `SkyPatcher.ini`), restart Skyrim and repeat the reloads. The line then reads `Card packs: 0 of M`, Settings > Gameplay says merchants have no packs, and the rest of Tessera stays active.
