# Running Debugging and Publishing

## Which platforms can I develop on and publish to?

The editor runs on Windows x64 and Apple Silicon macOS. Both can package desktop games for their host platform, Android games and Web games. Windows x64 can also package Linux x86_64 AppImages via WSL2, while Apple Silicon macOS can also package iOS and HarmonyOS games. Both hosts can also export [Xcode projects](<../Editor User Guide/Run Debug and Package.md#xcode-projects>) for macOS or iOS. These exports and Linux, mobile and Web packaging require a **C++ Source** project. **Standalone** uses the prebuilt runtime for the editor's host platform. See [Supported platforms](<../Ludork Documentation.md#supported-platforms>) for minimum versions and [Packaging](<../Editor User Guide/Run Debug and Package.md#packaging>) for required tools.

## Why is Play unavailable, and when do I use Construct or Export?

Complete a successful **Export** before the first **Play**. **C++ Source** projects also require a successful Debug build through **Construct** or `ludork-toolchain build native-build`. **Construct** compiles native code, while **Export** generates runtime Lua and material programs from project data; Lua, UI JSON, game data and localisation edits do not require a native build. Check the first reported error if preparation fails. See [Construct, Export and Play](<../Editor User Guide/Run Debug and Package.md#construct-export-and-play>).

## Does Live Debug save changes back to my project?

[Live Debug](<../Editor User Guide/Run Debug and Package.md#live-debug>) edits live map and Actor instances. These edits have no Undo/Redo and leave project documents unchanged. Saving the game can preserve their effects. Ludork saves [breakpoints, hit rules and watches](<../Editor User Guide/Run Debug and Package.md#debugger-settings>) in the project's `EditorCache` for later sessions. Stopping Play clears captured values and hit counts.

## Why is Confirm disabled in Pack Project?

Hover over the disabled button to view the reason. The entry script must declare a valid static `APP_NAME` (initially supplied through [New Project](<../Getting Started/Project Templates.md#template-reference>)). See [Packaging](<../Editor User Guide/Run Debug and Package.md#packaging>) for declaration rules and other packaging requirements.
