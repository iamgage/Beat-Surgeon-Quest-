// Runs the login encryption on a real Android system, on a plain native thread like in the mod
#include <android/log.h>
#include <dlfcn.h>
#include <jni.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fstream>
#include <iterator>
#include <thread>
#include "Chat.hpp"
#include "Events.hpp"
#include "Store.hpp"
#include "Sub.hpp"
#include "main.hpp"
extern "C" { JavaVM* modloader_jvm; }
// The parts of the mod that chat hands its messages to
namespace Surgeon {
    void Later(std::function<void()> run) { run(); }
    void Chat::Handle(Twitch::Message const&) {}
    void Events::Add(Event) {}
    Events::Event Events::Bits(int, std::string const&) { return {}; }
    std::optional<Events::Event> Events::Read(std::map<std::string, std::string> const&) { return {}; }
    bool Sub::Live(std::string const&) { return false; }
}
static char const* File = "/data/data/com.beatgames.beatsaber/files/beat-surgeon-login.bin";
static int bad = 0;
static void Check(char const* what, bool ok) { bad += !ok; __android_log_print(ANDROID_LOG_INFO, "VaultTest", "%s %s", ok ? "ok " : "BAD", what); }
static std::string Raw() { std::ifstream in(File, std::ios::binary); return {std::istreambuf_iterator<char>(in), {}}; }
static void Put(std::string const& data) { std::ofstream(File, std::ios::binary | std::ios::trunc) << data; }
extern "C" JNIEXPORT jint JNI_OnLoad(JavaVM* vm, void*) { modloader_jvm = vm; return JNI_VERSION_1_6; }
extern "C" JNIEXPORT void JNICALL Java_com_beatgames_beatsaber_Main_run(JNIEnv*, jclass) {
    std::thread([]() {
        using namespace Surgeon;
        std::string secret = "{\"access\":\"token-abc\",\"refresh\":\"token-def\"}";
        Store::Clear();
        Check("nothing at first", Store::Load().empty());
        Check("saves", Store::Save(secret));
        auto one = Raw();
        Check("nothing readable in the file", one.size() == 1 + 12 + secret.size() + 16 && one.find("token") == std::string::npos);
        struct stat info{};
        Check("only the game can open the file", stat(File, &info) == 0 && (info.st_mode & 0777) == 0600);
        Check("reads it back", Store::Load() == secret);
        Store::Save(secret);
        Check("different every time", Raw() != one && Raw().substr(1, 12) != one.substr(1, 12));
        auto changed = Raw(); changed[20] ^= 1; Put(changed);
        Check("a changed file is refused", Store::Load().empty());
        Check("and deleted", access(File, F_OK) != 0);
        Put("x"); Check("a broken file is refused", Store::Load().empty());
        Check("saves again after that", Store::Save(secret) && Store::Load() == secret);
        Check("a second file", Store::SaveNamed("links", "other") && Store::LoadNamed("links") == "other" && Store::Load() == secret);
        Store::ClearNamed("links"); Check("clears the second file only", Store::LoadNamed("links").empty() && Store::Load() == secret);
        void* found = dlsym(RTLD_DEFAULT, "JNI_GetCreatedJavaVMs"); void* art = dlopen("libart.so", RTLD_NOW);
        __android_log_print(ANDROID_LOG_INFO, "VaultTest", "note: finding Java by name here: %s, libart: %s", found ? "works" : "blocked", art ? "opens" : "blocked");
        Store::Clear(); Check("clears", Store::Load().empty());
        // Chat over TLS, and leaving it again, which must not take the app down
        for (auto channel : {"twitch", "monstercat", "twitch"}) {
            Twitch::Connect(channel);
            for (int i = 0; i < 200 && Twitch::Status().find("Reading") != 0; i++) usleep(100000);
            Check(("joins the chat of " + std::string(channel)).c_str(), Twitch::Status().find("Reading") == 0);
        }
        Twitch::Disconnect(); sleep(4);
        Check("still running after leaving", true);
        __android_log_print(ANDROID_LOG_INFO, "VaultTest", "done, %d wrong", bad);
    }).detach();
}
