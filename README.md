# Discord Rich Presence with player icons

A fork of [TechStudent10/discordrpc2](https://github.com/TechStudent10/discordrpc2) for Geometry Dash 2.2091 and Geode 6.1.

## Setup

1. Close Geometry Dash and put the Windows package in `Geometry Dash/geode/mods`. This fork uses the original mod ID. Keep only one copy.
2. For custom icons, enable More Icons 3.0.2 or newer. Vanilla icons work without it.
3. Start Discord and Geometry Dash. In Geode, open Discord Rich Presence settings and enable **Show player icon on Discord**.

The large Discord image shows the equipped cube in menus and on level previews. During play it follows player one's form, including the platformer jetpack. It uses your equipped colors and glow. The small badge shows difficulty, with stars and rating in its tooltip. Champions keeps its own logo. Presence updates every three seconds, so brief forms can be skipped.

## Personal Discord application

To use your own application, enter its public numeric ID in **Discord Application ID** and restart Geometry Dash. Leave it blank to restore the original app. Never enter a token or client secret. The mod uses public Discord CDN links for the original difficulty badges when a personal application is selected.

Discord controls the game icon beside the Go Live badge in voice channels. The Windows sync feature changes the application icon itself. Discord may cache it or show a detected game instead.

### Dynamic application icon on Windows

Use a dedicated Discord application. Its icon is public and applies everywhere the application appears. The last update stays on Discord after the game closes or sync is disabled.

1. Set **Discord Application ID** to your own application ID.
2. Run `./Set-IconCredential.ps1 -ApplicationId YOUR_ID` in PowerShell from this repository. Enter the application bot token at the masked prompt. The script checks the ID with Discord and stores the token as a generic Windows credential named `GDDiscordIcon/YOUR_ID`. Other software running as your Windows user can access this credential. Never put it in the mod settings.
3. Enable **Show player icon on Discord** and **Sync Discord application icon**, then restart the game.

Sync checks every three seconds and sends only changes. If Discord reports an exhausted quota, the mod waits for the reset and then uses the latest icon. A short-lived form may never reach the call row. The regular activity image still updates independently. To stop syncing, turn off **Sync Discord application icon**. Remove the credential from Windows Credential Manager to clear local access. Rotating the bot token in Discord revokes the old one.

## Image sharing

The setting defaults to off. Enabling it sends a transparent PNG of the rendered icon to [Tmpfiles.org](https://tmpfiles.org/api) for public hosting for one hour. Anyone with the URL can view it. Discord may cache it longer. The upload contains only the isolated icon, with a generic filename. The host can see your IP address.

The mod refreshes signed image links every four minutes as needed, reuses uploads for up to 59 minutes and shows the GD logo while waiting or if hosting fails. Turning the setting off stops new uploads and restores the GD logo on the next update. It cannot revoke existing uploads.

## Build

With the Geode 6.1 SDK and CLI configured, run `geode build`. CMake downloads the optional More Icons API headers and the pinned LodePNG encoder.
