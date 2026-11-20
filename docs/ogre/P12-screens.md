# Native Metal screen flow

With the P02 environment set, run `make ogre` and launch `build/fpsgame-ogre`. This run used an isolated home directory for the profile and settings. Mouse clicks, wheel events and key presses went through the running macOS window. Window captures are under `build/p12-flow/`.

| Screen | Action and observed result |
| --- | --- |
| Map | Clicked the scrollbar near the right end, then the center card. The strip showed Harbor through Complex with Refinery highlighted. |
| Loadout | Scrolled the gun list and clicked a row. The preview and deployed backpack both identified the SCAR-H. |
| Character | Clicked the uniform, opened Look and selected a skin swatch. The profile recorded uniform 1 and skin 2. |
| Gunsmith | Scrolled and selected Beretta M9. Clicking its lower gold dot opened the Under Rail part list beside the dot. |
| Settings | Clicked the sensitivity track. The slider moved and the settings file recorded 1.75. Opened Settings from both the map menu and Pause and returned to the originating screen. |
| Keybinds | Clicked Move Forward, pressed X, then backed out. The saved binding was 88 (X). |
| Inventory | Deployed, pressed G and right-clicked the first primary magazine. Four magazines became three and the notice reported a 20/20 magazine dropped and 0.34 kg removed. G closed the backpack. |
| Pause | Escape opened the six-item pause overlay. Clicked Settings, returned with Escape and clicked Main Menu to return to the map strip. |

Inspected the selected rows, labels, previews and item counts in the window captures. The window content was 1200 × 800 logical units on a 2× Retina display.
