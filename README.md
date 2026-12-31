# Beat Surgeon for Quest

A standalone Quest port of [Beat Surgeon](https://github.com/PhoenixtBlaze/BeatSurgeon) by **PhoenixBlaze0**, for Beat Saber **1.40.8**, **1.45.3** and **1.47**. Your Twitch chat gets to mess with your gameplay.

The idea, the effects and their settings are Phoenix's work. If you enjoy it, support him on [Twitch](https://www.twitch.tv/phoenixblaze0). Quest port by iamgage and PhoenixBlaze0.

Effects might not work properly. The assets are not ready for Quest yet and are being worked on.

## Install

1. Mod Beat Saber with ModsBeforeFriday.
2. Download the file for your game version from [Releases](https://github.com/iamgage/Beat-Surgeon-Quest-/releases) and upload it there. It installs what it needs by itself.

   | Beat Saber | File |
   | --- | --- |
   | 1.40.8 | `BeatSurgeon-Quest-1.40.8.qmod` |
   | 1.45.3 | `BeatSurgeon-Quest-1.45.3.qmod` |
   | 1.47 | `BeatSurgeon-Quest-1.47.0.qmod` |

3. In game, open **Beat Surgeon** in the mods menu on the left. Under **Live Services**, press the channel box, type your Twitch channel and press **Done**. Chat commands need no login.

No stream? Turn on **Try every effect in the next map** under **Settings** and play any unranked map.

## Commands

| Command | What it does |
| --- | --- |
| `!rainbow` | Notes cycle through all colors for 30 seconds |
| `!notecolor <left> <right>` | Sets the note colors, by name or hex: `!notecolor hot pink #00ffff`. Has its own switch under **Commands**, and needs two different colors unless you turn that off |
| `!ghost` | Hides the cubes for 30 seconds, only arrows are left |
| `!disappear` | Arrows vanish just before you hit them for 30 seconds |
| `!bomb`, `!bmsg <text>` | The next note looks like a bomb and shows the viewer's name or text when you cut it |
| `!faster`, `!superfast`, `!slower` | Changes the song speed for 30 seconds. **Turns scores off for that play** |
| `!flashbang` | A bright white flash of the lights |
| `!surgeon enable`, `!surgeon disable` | Moderators: all commands on or off |
| `!surgeon <command> on`, `off` | Moderators: one command on or off |

Faster and super fast start switched off, like on PC. Commands are blocked on maps ranked on BeatLeader, ScoreSaber or AccSaber. Multiplayer stays blocked until a Multiplayer+ room sync is connected.

## Stream events

Bits, subs, gift subs and raids start switched off. Turn them on under **Commands** if you want them: your next cuts spray sparkles, and names float past for subs and raids. Events that arrive in the menu or on a ranked map wait for your next unranked map, and a toggle switched off while they wait is checked again when they play.

Press **Connect Twitch** under **Live Services** to also get follows, chat replies and channel point rewards. The login goes through Phoenix's server like on PC, with his permission, and is kept encrypted in the game's private folder on your headset. Set up rewards under **Points**; they need an Affiliate or Partner channel. Viewers get their points back when an effect can't start. A command you switch off under **Commands** is off everywhere, so its reward disappears from Twitch too.

If you or the viewer supports Beat Surgeon, chat can also use `!glitter <bits>`, `!raid <raiders>`, `!smsg <text>`, `!subcubes <notes>` and `!fmsg <text>`.

## Other logins

Under **Live Services** you can connect YouTube live chat and Patreon through the same Beat Surgeon server as on PC. YouTube commands are read while you are live, and the menu says what it is waiting for. The Integration API stays off until you turn it on under **Settings**. It listens only on this headset.

## Not in this version

Floating chat is a beta feature and is not included. ChatPlex chat intake is not available on the Quest ChatPlex SDK. Extra supporter bomb fonts, explosions, raid cuts and outlines need the PC effect bundle, which is not in this build. Effects might not work properly because those Quest assets are not ready and are being worked on.

## Credits

- **[PhoenixBlaze0](https://github.com/PhoenixtBlaze)** made Beat Surgeon, its icons and its menu design. For the Quest version he wrote the YouTube and Patreon logins, EventSub, Multiplayer+ sync, the Integration API and much of the 1.2.0 update. His commits show up under Cursor, the tool he wrote them with.
- **[iamgage](https://github.com/iamgage)** made the Quest port and its versions for 1.40.8, 1.45.3 and 1.47.

Checking supporter passes uses [ed25519](https://github.com/orlp/ed25519) by Orson Peters.

## Building

`tools/setup.sh 1.45.3` prepares the folder for one game version. All versions share the same source, their libraries are listed in `versions`. The GitHub workflow builds all of them and attaches one file for each to a release.
