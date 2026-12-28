#include "Vault.hpp"

#include <fcntl.h>
#include <jni.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <vector>

#include "main.hpp"

extern "C" JavaVM* modloader_jvm; // from scotland2

namespace Surgeon::Vault {
    namespace {
        constexpr char const* Folder = "/data/data/com.beatgames.beatsaber/files";
        constexpr char const* File = "/data/data/com.beatgames.beatsaber/files/beat-surgeon-login.bin";
        constexpr char const* Alias = "beat_surgeon_login";
        constexpr char Version = 1;
        constexpr size_t IvSize = 12, TagSize = 16;

        // Java for the length of one job, on whatever thread this is
        class Java {
            bool attached = false;

        public:
            JNIEnv* env = nullptr;
            Java() {
                if (modloader_jvm->GetEnv((void**) &env, JNI_VERSION_1_6) == JNI_EDETACHED) {
                    if (modloader_jvm->AttachCurrentThread(&env, nullptr) != JNI_OK)
                        throw std::runtime_error("no Java on this thread");
                    attached = true;
                }
                if (!env || env->PushLocalFrame(48) != 0)
                    throw std::runtime_error("no room for Java");
            }
            ~Java() {
                if (env) {
                    env->ExceptionClear();
                    env->PopLocalFrame(nullptr);
                }
                if (attached)
                    modloader_jvm->DetachCurrentThread();
            }
            Java(Java const&) = delete;

            // Every Java error ends the job. The name of the step is all that goes in the log.
            void Check(char const* what) {
                if (env->ExceptionCheck()) {
                    env->ExceptionClear();
                    throw std::runtime_error(std::string(what) + " failed");
                }
            }
            template <class T>
            T Need(T value, char const* what) {
                Check(what);
                if (!value)
                    throw std::runtime_error(std::string(what) + " is missing");
                return value;
            }
            jclass Class(char const* name) { return Need(env->FindClass(name), name); }
            jstring Text(char const* text) { return Need(env->NewStringUTF(text), "a text"); }
            template <class... A>
            jobject New(jclass type, char const* arguments, A... a) {
                auto result = env->NewObject(type, Need(env->GetMethodID(type, "<init>", arguments), "a constructor"), a...);
                return Need(result, "a new object");
            }
            template <class... A>
            jobject Static(jclass type, char const* name, char const* signature, A... a) {
                auto result = env->CallStaticObjectMethod(type, Need(env->GetStaticMethodID(type, name, signature), name), a...);
                return Need(result, name);
            }
            // The result may be null
            template <class... A>
            jobject Get(jclass type, jobject on, char const* name, char const* signature, A... a) {
                auto result = env->CallObjectMethod(on, Need(env->GetMethodID(type, name, signature), name), a...);
                Check(name);
                return result;
            }
            template <class... A>
            void Call(jclass type, jobject on, char const* name, char const* signature, A... a) {
                env->CallVoidMethod(on, Need(env->GetMethodID(type, name, signature), name), a...);
                Check(name);
            }
            jbyteArray Bytes(char const* data, size_t size) {
                auto array = Need(env->NewByteArray((jsize) size), "bytes");
                env->SetByteArrayRegion(array, 0, (jsize) size, (jbyte const*) data);
                return array;
            }
            std::string Bytes(jbyteArray array) {
                std::string data((size_t) env->GetArrayLength(array), '\0');
                env->GetByteArrayRegion(array, 0, (jsize) data.size(), (jbyte*) data.data());
                return data;
            }
            void Wipe(jbyteArray array) {
                std::vector<jbyte> zero((size_t) env->GetArrayLength(array));
                env->SetByteArrayRegion(array, 0, (jsize) zero.size(), zero.data());
            }
        };

        jobject Store(Java& java, jclass type) {
            auto store = java.Static(type, "getInstance", "(Ljava/lang/String;)Ljava/security/KeyStore;", java.Text("AndroidKeyStore"));
            java.Call(type, store, "load", "(Ljava/security/KeyStore$LoadStoreParameter;)V", (jobject) nullptr);
            return store;
        }

        // The key, made on first use. Null when there is none and none should be made.
        jobject Key(Java& java, bool make) {
            auto type = java.Class("java/security/KeyStore");
            auto store = Store(java, type);
            if (auto key = java.Get(type, store, "getKey", "(Ljava/lang/String;[C)Ljava/security/Key;", java.Text(Alias), (jobject) nullptr))
                return key;
            if (!make)
                return nullptr;
            auto words = java.Class("java/lang/String");
            auto one = [&](char const* text) { return java.Need(java.env->NewObjectArray(1, words, java.Text(text)), "a list"); };
            auto builder = java.Class("android/security/keystore/KeyGenParameterSpec$Builder");
            auto spec = java.New(builder, "(Ljava/lang/String;I)V", java.Text(Alias), (jint) 3); // encrypt and decrypt
            java.Get(builder, spec, "setKeySize", "(I)Landroid/security/keystore/KeyGenParameterSpec$Builder;", (jint) 256);
            java.Get(builder, spec, "setBlockModes", "([Ljava/lang/String;)Landroid/security/keystore/KeyGenParameterSpec$Builder;", one("GCM"));
            java.Get(builder, spec, "setEncryptionPaddings", "([Ljava/lang/String;)Landroid/security/keystore/KeyGenParameterSpec$Builder;", one("NoPadding"));
            auto ready = java.Need(java.Get(builder, spec, "build", "()Landroid/security/keystore/KeyGenParameterSpec;"), "the key's rules");
            auto maker = java.Class("javax/crypto/KeyGenerator");
            auto generator = java.Static(maker, "getInstance", "(Ljava/lang/String;Ljava/lang/String;)Ljavax/crypto/KeyGenerator;", java.Text("AES"), java.Text("AndroidKeyStore"));
            java.Call(maker, generator, "init", "(Ljava/security/spec/AlgorithmParameterSpec;)V", ready);
            return java.Need(java.Get(maker, generator, "generateKey", "()Ljavax/crypto/SecretKey;"), "a new key");
        }

        void DropKey(Java& java) {
            auto type = java.Class("java/security/KeyStore");
            java.Call(type, Store(java, type), "deleteEntry", "(Ljava/lang/String;)V", java.Text(Alias));
        }

        std::string Encrypt(Java& java, std::string const& secret) {
            auto type = java.Class("javax/crypto/Cipher");
            auto cipher = java.Static(type, "getInstance", "(Ljava/lang/String;)Ljavax/crypto/Cipher;", java.Text("AES/GCM/NoPadding"));
            java.Call(type, cipher, "init", "(ILjava/security/Key;)V", (jint) 1, Key(java, true));
            // the Keystore picks a new random IV each time and refuses to take one
            auto iv = java.Bytes((jbyteArray) java.Need(java.Get(type, cipher, "getIV", "()[B"), "the IV"));
            if (iv.size() != IvSize)
                throw std::runtime_error("the IV has the wrong size");
            auto plain = java.Bytes(secret.data(), secret.size());
            auto locked = java.Get(type, cipher, "doFinal", "([B)[B", plain);
            java.Wipe(plain);
            return std::string(1, Version) + iv + java.Bytes((jbyteArray) java.Need(locked, "the encrypted text"));
        }

        std::string Decrypt(Java& java, std::string const& data) {
            if (data.size() < 1 + IvSize + TagSize || data[0] != Version)
                throw std::runtime_error("not a login file");
            auto key = java.Need(Key(java, false), "the key");
            auto rules = java.Class("javax/crypto/spec/GCMParameterSpec");
            auto spec = java.New(rules, "(I[B)V", (jint) (TagSize * 8), java.Bytes(data.data() + 1, IvSize));
            auto type = java.Class("javax/crypto/Cipher");
            auto cipher = java.Static(type, "getInstance", "(Ljava/lang/String;)Ljavax/crypto/Cipher;", java.Text("AES/GCM/NoPadding"));
            java.Call(type, cipher, "init", "(ILjava/security/Key;Ljava/security/spec/AlgorithmParameterSpec;)V", (jint) 2, key, spec);
            auto plain = (jbyteArray) java.Need(java.Get(type, cipher, "doFinal", "([B)[B", java.Bytes(data.data() + 1 + IvSize, data.size() - 1 - IvSize)), "the login");
            auto secret = java.Bytes(plain);
            java.Wipe(plain);
            return secret;
        }

        bool Save(std::string const& data) {
            mkdir(Folder, 0700);
            auto next = std::string(File) + ".new";
            unlink(next.c_str());
            int file = open(next.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
            if (file < 0)
                return false;
            bool good = write(file, data.data(), data.size()) == (ssize_t) data.size() && fsync(file) == 0;
            good &= close(file) == 0;
            good = good && rename(next.c_str(), File) == 0;
            if (!good)
                unlink(next.c_str());
            return good;
        }
    }

    void Wipe(std::string& secret) {
        auto at = const_cast<char volatile*>(secret.data());
        for (size_t i = 0; i < secret.size(); i++)
            at[i] = 0;
        secret.clear();
    }

    bool Write(std::string const& secret) {
        for (int again = 0; again < 2; again++) {
            try {
                Java java;
                if (again) // the old key may be broken, a new one starts clean
                    DropKey(java);
                if (Save(Encrypt(java, secret)))
                    return true;
                logger.warn("Could not write the login file");
            } catch (std::exception const& e) {
                logger.warn("Encrypting the login: {}", e.what());
            }
        }
        Clear();
        return false;
    }

    std::optional<std::string> Read() {
        std::ifstream in(File, std::ios::binary);
        if (!in)
            return std::nullopt;
        std::string data((std::istreambuf_iterator<char>(in)), {});
        try {
            Java java;
            return Decrypt(java, data);
        } catch (std::exception const& e) {
            logger.warn("The saved login can't be read any more: {}", e.what());
            Clear();
            return std::nullopt;
        }
    }

    void Clear() { unlink(File); }
}
