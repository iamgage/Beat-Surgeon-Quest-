# Packing the PC effects for Quest

For PhoenixBlaze0, who has the Unity project these assets come from. The assets are his and are not in this repo.

1. Install **Android Build Support** for your Unity version in Unity Hub (Installs > Add modules).
2. Copy `Editor/BeatSurgeonQuestPacker.cs` into an `Editor` folder in the project's `Assets`.
3. **Beat Surgeon > Check for Quest** lists what is missing or won't work on Quest. **Beat Surgeon > Pack for Quest** also builds the bundles.

The result is in `BeatSurgeonQuest/<Unity version>/`, next to `Assets`: `surgeoneffects`, `surgeonfonts` and `report.txt`. Names are kept as they are in `BundleRegistry.cs` of the PC mod.

Beat Saber 1.40.8 uses an older Unity version than 1.45.3 and 1.47, so pack with a matching Unity version for each.

The Quest mod does not load these bundles yet.
