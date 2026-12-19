Unreal II: The Awakening: the patched game files

Four of the game's own files, changed by the port's patch sets and made from the Steam release (version 1403, the
game's last patch). They are for that version of the game and this port's engine (its Linux archive or Android app).

  System/Engine.u
  System/U2.u
  System/U2Menus.int
  UIScripts/U2Menus.ui

They add four options:

- Options > Game > Ragdoll Cleanup Seconds: a body is cleaned up that many seconds after it comes to rest, 5 to 300,
  60 by default (the shipped game: 2 to 5). Max Ragdoll Deaths goes up to 20.
- Options > Game > Player Speed: your running, swimming and climbing speed, 1.00 to 3.00.
- Options > HUD > UI Scale: the size of the HUD, menus and console: Auto, 1x, 2x or 3x.
- Options > Misc (Shadows) > Blob Under Shadows: a blob shadow under each character as well as its projected
  shadow, off by default.

Linux

1. Extract the port's Linux archive into the game folder (its README.txt).
2. Keep a copy of the game's own four files listed above.
3. Extract this archive into the game folder, the one that holds System and UIScripts. Its files replace the game's.

To go back, put the four copies back.

Android

1. Keep a copy of the four files of your Unreal2 folder.
2. Extract this archive into the Unreal2 folder, on the device or before you copy the folder there.
3. If the app plays the game from its internal storage, tap "Copy to internal storage": it copies the changed files.

To go back, put the four copies back into the Unreal2 folder (and copy to internal storage again).
