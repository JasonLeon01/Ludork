# Projects and Upgrades

## Which project template should I choose?

Choose **Standalone** to build gameplay with Lua, Blueprint, data and assets using the prebuilt runtime without a native compiler. Choose **C++ Source** to modify native services or bindings, or to package for Linux, iOS, HarmonyOS, Android or Web. Video playback is an independent template option. See [Template reference](<../Getting Started/Project Templates.md#template-reference>).

## Why is a project template unavailable, and can I create projects offline?

A project can be created offline when the selected base and game content are available locally or in the versioned cache. Otherwise the editor downloads the missing archives from the GitHub Release matching its full version. See [Obtaining templates](<../Getting Started/Project Templates.md#obtaining-templates>).

## Will updating Ludork automatically update an existing project?

Updates to the Game project and default templates do not automatically modify projects already created from them; apply any desired changes to each project manually. `Main.proj.version` records the engine compatibility version (`v1.0` for this edition), which is separate from the game's release version and save format. See [Template variants](<../Lua and Blueprint Scripting/Default Gameplay/Default Template Overview.md#template-variants>) and [Main.proj](<../Editor User Guide/Project Settings and Asset Layout.md#mainproj>).
