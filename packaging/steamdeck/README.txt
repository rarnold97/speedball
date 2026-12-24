Speedball for Steam Deck | Native Linux x86-64

1. In Steam choose Power > Switch to Desktop. Extract the entire .tar.gz
   with Dolphin. Leave install.sh and the game folder together.
2. Inside the extracted Speedball folder, right-click empty space, choose
   Open Terminal Here and run

       bash install.sh

   Use your normal account. No sudo, system package changes or Proton needed.
3. In the desktop Steam client choose Add a Game > Add a Non-Steam Game.
   Select Speedball. If it is missing, use Browse to select the installed
   executable (press Ctrl+H to see hidden folders)

       ~/.local/opt/speedball-steamdeck/speedball

4. Return to Gaming Mode. Open Library > Non-Steam > Speedball. Use a
   Gamepad layout in Steam Input. Leave forced compatibility tools off.
   The 16:9 picture has small bars above and below on the handheld screen.

To update, quit the game, extract the new release into a fresh folder and
run its installer again. Keep personal files outside the managed directory.
Steam stores a shortcut and does not update this download automatically.

To remove, quit the game and run this from the extracted folder

    bash install.sh --uninstall

Remove the shortcut from Steam separately. Preferences and user DLC under
~/.local/share/Speedball/Speedball are kept. Keep install.sh for removal.

This is a community install. Physical Steam Deck testing is pending.
