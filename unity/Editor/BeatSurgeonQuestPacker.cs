// Packs Beat Surgeon's own Unity assets for Quest.
// Put this file in an Editor folder of the Beat Surgeon Unity project, then use Beat Surgeon > Pack for Quest.
// It only reads the project's assets. The result goes to BeatSurgeonQuest/<Unity version>/ next to Assets.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using UnityEditor;
using UnityEngine;

namespace BeatSurgeon.QuestTools
{
    public static class QuestPacker
    {
        private const string EffectsBundle = "surgeoneffects";
        private const string FontsBundle = "surgeonfonts";
        private const string ExplosionPrefab = "assets/prefabs/surgeonexplosion.prefab";
        private const string TwitchPrefab = "assets/prefabs/twitchcontroller.prefab";

        // The names in BundleRegistry.cs of the PC mod
        private static readonly string[] Prefabs =
        {
            "assets/prefabs/assetbundlemap.prefab",
            ExplosionPrefab,
            "assets/seismicshockwaveemitter/prefabs/pf_seismicshockwaveparticleemitter.prefab",
            TwitchPrefab,
        };

        private static readonly string[] Others =
        {
            "assets/material/10000bitatlas.mat",
            "assets/material/1000bitatlas.mat",
            "assets/material/100bitatlas.mat",
            "assets/material/1bitatlas.mat",
            "assets/material/5000bitatlas.mat",
            "assets/material/beon sdf material.mat",
            "assets/material/bitshypercube.mat",
            "assets/material/bombnote.mat",
            "assets/material/firework_flame_mat.mat",
            "assets/material/firework_heart_mat.mat",
            "assets/material/firework_sparkle_mat.mat",
            "assets/material/flame.mat",
            "assets/material/flame.png",
            "assets/material/glitternote.mat",
            "assets/material/glowcolorinstanced.mat",
            "assets/material/heart.mat",
            "assets/material/heart.png",
            "assets/material/hidden.mat",
            "assets/material/noglowsprite.mat",
            "assets/material/note.mat",
            "assets/material/notecircle.mat",
            "assets/material/saberburnmarkcenter.mat",
            "assets/material/saberburnmarksparkle.mat",
            "assets/material/sparkle - copy.mat",
            "assets/material/sparkle.mat",
            "assets/material/sparkle.png",
            "assets/material/subhypercube.mat",
            "assets/material/teko-medium sdf material.mat",
            "assets/material/trailmaterial.mat",
            "assets/mesh/arrow.asset",
            "assets/mesh/bomb.asset",
            "assets/mesh/cube_010.asset",
            "assets/mesh/cubenotesmooth.asset",
            "assets/mesh/cubenotesmoothhd.asset",
        };

        private static readonly string[] ExplosionChildren =
        {
            "Sparks", "Hearts", "Flame", "Lightning", "Shockwave",
            "Glitter1", "Glitter100", "Glitter1000", "Glitter5000", "Glitter10000",
            "RaidFountainOutline", "RaidFountainCutBurst",
        };

        private static readonly string[] TwitchChildren =
        {
            "Bits/BitsHyperCube/Bomb", "Bits/BitsHyperCube/Outline/OutlineParticles", "Bits/BitsHyperCube/BitsHyperCubeBurst",
            "NewFollower/FollowerListCanvas/Line", "NewFollower/FollowerListCanvas/Start", "NewFollower/FollowerListCanvas/End",
            "Subscriber/SubscriberCanvas", "SubHyperCube", "SubHyperCubeBurst", "TrailCube", "BombParticles",
            "1BitParticle", "1BitParticleSpecial", "100BitParticle", "100BitParticleSpecial", "1000BitParticle", "1000BitParticleSpecial",
            "5000BitParticle", "5000BitParticleSpecial", "10000BitParticle", "10000BitParticleSpecial",
        };

        private sealed class Report
        {
            public readonly List<string> Problems = new List<string>();
            public readonly List<string> Notes = new List<string>();

            public string Write(IEnumerable<string> effects, IEnumerable<string> fonts)
            {
                var text = new StringBuilder();
                text.AppendLine("Beat Surgeon for Quest, packed with Unity " + Application.unityVersion);
                text.AppendLine();
                Part(text, "Problems", Problems);
                Part(text, "Worth a look", Notes);
                Part(text, EffectsBundle, effects);
                Part(text, FontsBundle, fonts);
                return text.ToString();
            }

            private static void Part(StringBuilder text, string title, IEnumerable<string> lines)
            {
                var all = lines.ToList();
                text.AppendLine(title + " (" + all.Count + ")");
                foreach (string line in all)
                    text.AppendLine("  " + line);
                text.AppendLine();
            }
        }

        [MenuItem("Beat Surgeon/Check for Quest")]
        public static void CheckOnly()
        {
            Go(false);
        }

        [MenuItem("Beat Surgeon/Pack for Quest")]
        public static void Pack()
        {
            Go(true);
        }

        private static void Go(bool pack)
        {
            var report = new Report();
            var inProject = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            foreach (string path in AssetDatabase.GetAllAssetPaths())
                inProject[path] = path;

            // Whatever is already marked for the PC bundles, plus every name the PC mod asks for
            var effects = new SortedSet<string>(AssetDatabase.GetAssetPathsFromAssetBundle(EffectsBundle), StringComparer.OrdinalIgnoreCase);
            foreach (string name in Prefabs.Concat(Others))
            {
                if (inProject.TryGetValue(name, out string real))
                    effects.Add(real);
                else if (Prefabs.Contains(name))
                    report.Problems.Add("Not in this project: " + name);
                else
                    report.Notes.Add("Not in this project: " + name);
            }

            var fonts = new SortedSet<string>(AssetDatabase.GetAssetPathsFromAssetBundle(FontsBundle), StringComparer.OrdinalIgnoreCase);
            if (fonts.Count == 0)
                report.Problems.Add("No fonts. Mark the TextMeshPro font assets with the asset bundle name " + FontsBundle);
            effects.ExceptWith(fonts); // an asset can only be in one bundle

            CheckChildren(inProject, ExplosionPrefab, ExplosionChildren, report);
            CheckChildren(inProject, TwitchPrefab, TwitchChildren, report);
            foreach (string path in effects)
                CheckPrefab(path, report);
            CheckShaders(effects.Concat(fonts).ToArray(), report);
            if (PlayerSettings.stereoRenderingPath != StereoRenderingPath.SinglePass && PlayerSettings.stereoRenderingPath != StereoRenderingPath.Instancing)
                report.Notes.Add("Stereo Rendering is " + PlayerSettings.stereoRenderingPath + ". Quest draws both eyes at once, so effects may show in one eye only. Set up XR for Android with Multiview");

            string folder = Path.Combine(Path.GetDirectoryName(Application.dataPath), "BeatSurgeonQuest", Application.unityVersion);
            Directory.CreateDirectory(folder);
            bool packed = pack && Build(folder, effects, fonts, report);

            string file = Path.Combine(folder, "report.txt");
            string all = report.Write(effects, fonts);
            File.WriteAllText(file, all);
            Debug.Log(all);
            string result = !pack ? "Checked." : packed ? "Packed for Quest." : "Could not pack. The report says why.";
            EditorUtility.DisplayDialog("Beat Surgeon for Quest", result + "\n\nProblems: " + report.Problems.Count + "\nWorth a look: " + report.Notes.Count, "Open the folder");
            EditorUtility.RevealInFinder(file);
        }

        private static bool Build(string folder, ICollection<string> effects, ICollection<string> fonts, Report report)
        {
            if (!BuildPipeline.IsBuildTargetSupported(BuildTargetGroup.Android, BuildTarget.Android))
            {
                report.Problems.Add("Android Build Support is not installed for this Unity version. Add it in Unity Hub under Installs > Add modules");
                return false;
            }

            var builds = new List<AssetBundleBuild>();
            if (effects.Count > 0)
                builds.Add(new AssetBundleBuild { assetBundleName = EffectsBundle, assetNames = effects.ToArray() });
            if (fonts.Count > 0)
                builds.Add(new AssetBundleBuild { assetBundleName = FontsBundle, assetNames = fonts.ToArray() });
            if (builds.Count == 0)
            {
                report.Problems.Add("Found nothing to pack. Is this the Beat Surgeon project?");
                return false;
            }

            AssetBundleManifest manifest = BuildPipeline.BuildAssetBundles(folder, builds.ToArray(), BuildAssetBundleOptions.ChunkBasedCompression | BuildAssetBundleOptions.ForceRebuildAssetBundle, BuildTarget.Android);
            if (manifest == null)
            {
                report.Problems.Add("Unity could not build the bundles. The Console says why");
                return false;
            }

            foreach (string name in manifest.GetAllAssetBundles())
            {
                report.Notes.Add(name + ": " + new FileInfo(Path.Combine(folder, name)).Length / 1024 + " KB");
                foreach (string needed in manifest.GetAllDependencies(name))
                    report.Notes.Add(name + " needs " + needed + " to be loaded first");
            }
            return true;
        }

        private static void CheckChildren(Dictionary<string, string> inProject, string prefab, string[] wanted, Report report)
        {
            if (!inProject.TryGetValue(prefab, out string real))
                return; // already reported
            var root = AssetDatabase.LoadAssetAtPath<GameObject>(real);
            if (root == null)
                return;
            var names = new HashSet<string>(root.GetComponentsInChildren<Transform>(true).Select(one => one.name));
            foreach (string child in wanted)
                if (child.Contains("/") ? root.transform.Find(child) == null : !names.Contains(child))
                    report.Notes.Add(root.name + " has no " + child);
        }

        private static void CheckPrefab(string path, Report report)
        {
            var root = AssetDatabase.LoadAssetAtPath<GameObject>(path);
            if (root == null)
                return;
            foreach (Transform one in root.GetComponentsInChildren<Transform>(true))
            {
                if (GameObjectUtility.GetMonoBehavioursWithMissingScriptCount(one.gameObject) > 0)
                    report.Problems.Add(path + ": " + one.name + " has a missing script");
                foreach (MonoBehaviour script in one.GetComponents<MonoBehaviour>())
                {
                    // Quest can only use scripts that are in the game itself
                    string from = script == null ? "" : script.GetType().Assembly.GetName().Name;
                    if (from.Length > 0 && !from.StartsWith("Unity", StringComparison.Ordinal))
                        report.Problems.Add(path + ": " + one.name + " uses the script " + script.GetType().Name + ", which Quest does not have");
                }
                foreach (Renderer renderer in one.GetComponents<Renderer>())
                    if (renderer.enabled && renderer.sharedMaterials.All(material => material == null))
                        report.Problems.Add(path + ": " + one.name + " has no material");
                var particles = one.GetComponent<ParticleSystem>();
                if (particles != null && particles.main.maxParticles > 1000)
                    report.Notes.Add(path + ": " + one.name + " allows " + particles.main.maxParticles + " particles, which can be a lot for Quest");
            }
        }

        private static void CheckShaders(string[] paths, Report report)
        {
            var shaders = new SortedDictionary<string, string>(StringComparer.Ordinal);
            foreach (string path in AssetDatabase.GetDependencies(paths, true))
            {
                var material = AssetDatabase.LoadAssetAtPath<Material>(path);
                if (material == null)
                    continue;
                if (material.shader == null || material.shader.name == "Hidden/InternalErrorShader")
                    report.Problems.Add(path + ": its shader is missing, so it would be pink");
                else
                    shaders[material.shader.name] = AssetDatabase.GetAssetPath(material.shader);
            }
            foreach (KeyValuePair<string, string> shader in shaders)
            {
                report.Notes.Add("Shader: " + shader.Key);
                if (!shader.Value.EndsWith(".shader", StringComparison.OrdinalIgnoreCase) || !File.Exists(shader.Value))
                    continue;
                string code = File.ReadAllText(shader.Value);
                if (code.Contains("GrabPass"))
                    report.Problems.Add(shader.Key + " uses GrabPass, which is very slow on Quest");
                if (code.Contains("#pragma geometry"))
                    report.Problems.Add(shader.Key + " uses a geometry shader, which Quest is bad at");
                if (!code.Contains("#pragma surface") && !code.Contains("UNITY_VERTEX_OUTPUT_STEREO"))
                    report.Notes.Add(shader.Key + " has no UNITY_VERTEX_OUTPUT_STEREO, so it may show in one eye only");
            }
        }
    }
}
