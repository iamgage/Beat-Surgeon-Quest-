// Runs the login encryption on a real Android system, on a plain native thread like in the mod
#include <android/log.h>
#include <jni.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fstream>
#include <iterator>
#include <thread>
#include "Vault.hpp"
extern "C" { JavaVM* modloader_jvm; }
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
        Vault::Clear();
        Check("nothing at first", !Vault::Read());
        Check("saves", Vault::Write(secret));
        auto one = Raw();
        Check("nothing readable in the file", one.size() == 1 + 12 + secret.size() + 16 && one.find("token") == std::string::npos);
        struct stat info{};
        Check("only the game can open the file", stat(File, &info) == 0 && (info.st_mode & 0777) == 0600);
        Check("reads it back", Vault::Read() == secret);
        Vault::Write(secret);
        Check("different every time", Raw() != one && Raw().substr(1, 12) != one.substr(1, 12));
        auto changed = Raw(); changed[20] ^= 1; Put(changed);
        Check("a changed file is refused", !Vault::Read());
        Check("and deleted", access(File, F_OK) != 0);
        Put("x"); Check("a broken file is refused", !Vault::Read());
        Check("saves again after that", Vault::Write(secret) && Vault::Read() == secret);
        auto wiped = secret; auto at = wiped.data(); size_t size = wiped.size(); Vault::Wipe(wiped);
        bool zero = true; for (size_t i = 0; i < size; i++) zero &= at[i] == 0;
        Check("wipes", zero && wiped.empty());
        Vault::Clear(); Check("clears", !Vault::Read());
        __android_log_print(ANDROID_LOG_INFO, "VaultTest", "done, %d wrong", bad);
    }).detach();
}
