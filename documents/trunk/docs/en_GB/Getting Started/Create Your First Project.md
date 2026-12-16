# Create Your First Project

Create a Standalone project from a template, open its initial map, export its assets and run it in the editor.

## Create the project

1. On the **Start Page**, select **New Project**.

![Ludork Start page with recent-project and project-creation actions](../../../images/getting-started/start-page.webp)

2. Select **Standalone** and leave **Empty** selected under **Game template**.
3. Leave **Enable video playback (FFmpeg)** disabled unless the game must play video. For optional AI assistance, select [Install AI development guide and MCP configuration](<../Editor User Guide/Connecting AI tools with MCP.md#connect-a-project>) before creating the project.
4. Choose an existing destination directory, enter a new project name and fill in the required **APP_NAME** field. Their separate roles are described in [Project Templates](<Project Templates.md#template-reference>).
5. Confirm the destination path and select **Create**. Ludork opens `Main.proj` when creation finishes.

> **Note:** Release editors download the matching template on first use. See [Obtaining templates](<Project Templates.md#obtaining-templates>) for availability, offline reuse and cancellation.

![New Project window with the Standalone template selected](../../../images/getting-started/new-project.webp)

## Save and run

1. Select a map in the **Map List**.
2. Select **Export** and resolve any reported errors. **Play** requires a successful export.
3. Select **Play**. Windows supports embedded or individual-window mode; other platforms use an individual window. See [Construct, Export and Play](<../Editor User Guide/Run Debug and Package.md#construct-export-and-play>) for window settings and export details.
4. Open **Console** to view runtime output. Project editing is disabled while the game runs unless [Live Debug](<../Editor User Guide/Run Debug and Package.md#live-debug>) was enabled before Play.
5. Select the same button, now **Stop**, to end the game and resume editing.

The runtime creates user configuration when none exists for the project's `APP_NAME`; otherwise it reuses the existing settings. See [Game configuration](<../Editor User Guide/Project Settings and Asset Layout.md#game-configuration>) for its format, location and sharing rules.
