// Based on the chat reader of iamgage's TwitchBSR.

#include "Twitch.hpp"

#include <jni.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <map>
#include <mutex>
#include <random>
#include <thread>

#include "Chat.hpp"
#include "Events.hpp"
#include "Sub.hpp"
#include "main.hpp"

extern JavaVM* modloader_jvm; // from scotland2

namespace Surgeon::Twitch {
    namespace {
        std::atomic<int> turn = 0; // a new connection makes the old one stop
        std::mutex lock;
        std::string status = "Not connected";
        jobject openSocket = nullptr; // global ref to the live SSLSocket

        JavaVM* Vm() { return modloader_jvm; }

        JNIEnv* Env() {
            auto vm = Vm();
            if (!vm)
                return nullptr;
            JNIEnv* env = nullptr;
            if (vm->GetEnv((void**) &env, JNI_VERSION_1_6) == JNI_OK)
                return env;
            return vm->AttachCurrentThread(&env, nullptr) == JNI_OK ? env : nullptr;
        }

        bool Ok(JNIEnv* env) {
            if (!env->ExceptionCheck())
                return true;
            env->ExceptionClear();
            return false;
        }

        struct Frame {
            JNIEnv* env;
            bool ok;
            Frame(JNIEnv* env, jint size = 64) : env(env), ok(env && env->PushLocalFrame(size) == 0) {}
            ~Frame() {
                if (ok)
                    env->PopLocalFrame(nullptr);
            }
        };

        void Close(JNIEnv* env, jobject socket) {
            if (!env || !socket)
                return;
            Frame frame(env);
            env->CallVoidMethod(socket, env->GetMethodID(env->GetObjectClass(socket), "close", "()V"));
            Ok(env);
            env->DeleteGlobalRef(socket);
        }

        void Say(int mine, std::string text) {
            {
                std::lock_guard guard(lock);
                if (mine != turn)
                    return;
                status = std::move(text);
            }
            Later(RefreshMenus);
        }

        bool Send(JNIEnv* env, jobject socket, std::string const& data) {
            Frame frame(env);
            if (!frame.ok)
                return false;
            jobject out = env->CallObjectMethod(socket, env->GetMethodID(env->GetObjectClass(socket), "getOutputStream", "()Ljava/io/OutputStream;"));
            if (!Ok(env) || !out)
                return false;
            jbyteArray bytes = env->NewByteArray((jsize) data.size());
            env->SetByteArrayRegion(bytes, 0, (jsize) data.size(), (jbyte const*) data.data());
            jclass stream = env->FindClass("java/io/OutputStream");
            env->CallVoidMethod(out, env->GetMethodID(stream, "write", "([B)V"), bytes);
            env->CallVoidMethod(out, env->GetMethodID(stream, "flush", "()V"));
            return Ok(env);
        }

        // Bytes read, 0 on timeout, -1 when the connection is gone
        int Recv(JNIEnv* env, jobject socket, char* part, int size) {
            Frame frame(env);
            if (!frame.ok)
                return -1;
            jobject in = env->CallObjectMethod(socket, env->GetMethodID(env->GetObjectClass(socket), "getInputStream", "()Ljava/io/InputStream;"));
            if (!Ok(env) || !in)
                return -1;
            jbyteArray bytes = env->NewByteArray(size);
            jint got = env->CallIntMethod(in, env->GetMethodID(env->FindClass("java/io/InputStream"), "read", "([B)I"), bytes);
            if (env->ExceptionCheck()) {
                auto thrown = env->ExceptionOccurred();
                env->ExceptionClear();
                jclass timeout = env->FindClass("java/net/SocketTimeoutException");
                bool quiet = thrown && env->IsInstanceOf(thrown, timeout);
                if (thrown)
                    env->DeleteLocalRef(thrown);
                return quiet ? 0 : -1;
            }
            if (got <= 0)
                return -1;
            env->GetByteArrayRegion(bytes, 0, got, (jbyte*) part);
            return got;
        }

        // Twitch writes spaces and a few others differently in tags
        std::string Plain(std::string const& raw) {
            std::string text;
            for (size_t i = 0; i < raw.size(); i++) {
                if (raw[i] != '\\' || i + 1 == raw.size()) {
                    text += raw[i];
                    continue;
                }
                char next = raw[++i];
                text += next == 's' ? ' ' : next == ':' ? ';' : next == 'r' || next == 'n' ? ' ' : next;
            }
            return text;
        }

        std::map<std::string, std::string> Tags(std::string const& raw) {
            std::map<std::string, std::string> tags;
            for (size_t at = 0; at < raw.size();) {
                size_t end = std::min(raw.find(';', at), raw.size());
                auto pair = raw.substr(at, end - at);
                if (auto eq = pair.find('='); eq != std::string::npos)
                    tags[pair.substr(0, eq)] = Plain(pair.substr(eq + 1));
                at = end + 1;
            }
            return tags;
        }

        // In a shared chat, messages of the other channels come along
        bool Elsewhere(std::map<std::string, std::string>& tags) { return !tags["source-room-id"].empty() && tags["source-room-id"] != tags["room-id"]; }

        void Read(std::string const& line) {
            if (line[0] == '@' && line.find(" :tmi.twitch.tv USERNOTICE #") == line.find(' ')) {
                auto tags = Tags(line.substr(1, line.find(' ') - 1));
                if (!Elsewhere(tags) && !Sub::Live(tags["msg-id"] == "raid" ? "channel.raid" : "channel.subscribe"))
                    Later([tags]() {
                        if (auto event = Events::Read(tags))
                            Events::Add(*event);
                    });
                return;
            }
            size_t command = line.find(" PRIVMSG #");
            size_t start = command == std::string::npos ? command : line.find(" :", command);
            if (start == std::string::npos)
                return;
            std::map<std::string, std::string> tags;
            size_t prefix = 0;
            if (line[0] == '@') {
                size_t space = line.find(' ');
                tags = Tags(line.substr(1, space - 1));
                prefix = space + 1;
            }
            Message m;
            m.id = tags["user-id"];
            m.text = line.substr(start + 2);
            m.user = tags["display-name"];
            if (m.user.empty()) {
                size_t bang = line.find('!', prefix);
                if (line[prefix] == ':' && bang != std::string::npos)
                    m.user = line.substr(prefix + 1, bang - prefix - 1);
            }
            bool broadcaster = false, moderator = false, vip = false, founder = false;
            for (size_t at = 0; at < tags["badges"].size();) {
                size_t end = std::min(tags["badges"].find(',', at), tags["badges"].size());
                auto badge = tags["badges"].substr(at, end - at);
                auto name = badge.substr(0, badge.find('/'));
                broadcaster |= name == "broadcaster";
                moderator |= name == "moderator" || name == "lead_moderator";
                vip |= name == "vip";
                founder |= name == "founder";
                at = end + 1;
            }
            m.broadcaster = broadcaster;
            m.mod = tags["mod"] == "1" || moderator;
            m.vip = vip;
            m.sub = tags["subscriber"] == "1" || founder;
            bool elsewhere = Elsewhere(tags);
            if (int bits = std::atoi(tags["bits"].c_str()); bits > 0 && !elsewhere)
                Later([bits, name = m.user]() { Events::Add(Events::Bits(bits, name)); });
            if (!elsewhere && m.text.find('!') != std::string::npos)
                Later([m]() { Chat::Handle(m); });
        }

        jobject Dial() {
            auto env = Env();
            if (!env)
                return nullptr;
            Frame frame(env, 64);
            if (!frame.ok)
                return nullptr;
            jclass contextClass = env->FindClass("javax/net/ssl/SSLContext");
            jobject context = env->CallStaticObjectMethod(contextClass, env->GetStaticMethodID(contextClass, "getDefault", "()Ljavax/net/ssl/SSLContext;"));
            if (!Ok(env) || !context)
                return nullptr;
            jobject factory = env->CallObjectMethod(context, env->GetMethodID(contextClass, "getSocketFactory", "()Ljavax/net/ssl/SSLSocketFactory;"));
            if (!Ok(env) || !factory)
                return nullptr;
            jclass factoryClass = env->FindClass("javax/net/ssl/SSLSocketFactory");
            // Connect the plain socket first, then require the certificate name before the handshake.
            jobject socket = env->CallObjectMethod(factory, env->GetMethodID(factoryClass, "createSocket", "()Ljava/net/Socket;"));
            if (!Ok(env) || !socket)
                return nullptr;
            auto fail = [&]() {
                env->CallVoidMethod(socket, env->GetMethodID(env->GetObjectClass(socket), "close", "()V"));
                Ok(env);
                return nullptr;
            };
            jclass addressClass = env->FindClass("java/net/InetSocketAddress");
            jobject address = env->NewObject(addressClass, env->GetMethodID(addressClass, "<init>", "(Ljava/lang/String;I)V"), env->NewStringUTF("irc.chat.twitch.tv"), 6697);
            env->CallVoidMethod(socket, env->GetMethodID(env->FindClass("java/net/Socket"), "connect", "(Ljava/net/SocketAddress;)V"), address);
            if (!Ok(env))
                return fail();
            jclass socketClass = env->FindClass("javax/net/ssl/SSLSocket");
            jobject params = env->CallObjectMethod(socket, env->GetMethodID(socketClass, "getSSLParameters", "()Ljavax/net/ssl/SSLParameters;"));
            if (!Ok(env) || !params)
                return fail();
            env->CallVoidMethod(params, env->GetMethodID(env->FindClass("javax/net/ssl/SSLParameters"), "setEndpointIdentificationAlgorithm", "(Ljava/lang/String;)V"), env->NewStringUTF("HTTPS"));
            env->CallVoidMethod(socket, env->GetMethodID(socketClass, "setSSLParameters", "(Ljavax/net/ssl/SSLParameters;)V"), params);
            env->CallVoidMethod(socket, env->GetMethodID(socketClass, "startHandshake", "()V"));
            if (!Ok(env))
                return fail();
            env->CallVoidMethod(socket, env->GetMethodID(env->FindClass("java/net/Socket"), "setSoTimeout", "(I)V"), 60000);
            if (!Ok(env))
                return fail();
            return env->NewGlobalRef(socket);
        }

        // Reads until the connection drops. True when it had joined the channel.
        bool Listen(jobject s, std::string const& channel, int mine) {
            auto env = Env();
            if (!env)
                return false;
            std::mt19937 random(std::random_device{}());
            if (!Send(env, s, "CAP REQ :twitch.tv/tags twitch.tv/commands\r\nPASS SCHMOOPIIE\r\nNICK justinfan" + std::to_string(10000 + random() % 80000) + "\r\nJOIN #" + channel + "\r\n"))
                return false;
            bool joined = false, asked = false;
            std::string buffer;
            char part[4096];
            while (mine == turn) {
                int got = Recv(env, s, part, sizeof part);
                if (got == 0 && !asked) {
                    // a quiet chat is normal, so ask Twitch if it is still there before giving up on it
                    if (!Send(env, s, "PING :surgeon\r\n"))
                        break;
                    asked = true;
                    continue;
                }
                if (got <= 0)
                    break;
                asked = false;
                buffer.append(part, (size_t) got);
                for (size_t end; (end = buffer.find("\r\n")) != std::string::npos; buffer.erase(0, end + 2)) {
                    auto line = buffer.substr(0, end);
                    if (line.empty())
                        continue;
                    if (line.starts_with("PING"))
                        Send(env, s, "PONG" + line.substr(4) + "\r\n");
                    else if (!joined && line.find(" ROOMSTATE #") != std::string::npos) { // only sent for channels that exist
                        joined = true;
                        logger.info("Reading the chat of {}", channel);
                        Say(mine, "Reading the chat of " + channel);
                    } else if (line.starts_with(":tmi.twitch.tv RECONNECT"))
                        return joined;
                    else
                        Read(line);
                }
                if (buffer.size() > 65536)
                    break;
            }
            return joined;
        }

        void Run(std::string channel, int mine) {
            int wait = 2;
            while (mine == turn) {
                jobject s = Dial();
                if (s) {
                    bool current;
                    {
                        std::lock_guard guard(lock);
                        current = mine == turn;
                        if (current)
                            openSocket = s;
                    }
                    if (current && Listen(s, channel, mine))
                        wait = 2;
                    auto env = Env();
                    std::lock_guard guard(lock);
                    if (openSocket == s)
                        openSocket = nullptr;
                    Close(env, s);
                }
                if (mine != turn)
                    return;
                Say(mine, "Trying to reach the chat of " + channel);
                for (int i = 0; i < wait * 10 && mine == turn; i++)
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                wait = std::min(wait * 2, 30);
            }
        }

        int Stop(std::string text) {
            std::lock_guard guard(lock);
            int mine = ++turn;
            if (openSocket) {
                if (Frame frame(Env()); frame.ok) {
                    auto env = frame.env;
                    env->CallVoidMethod(openSocket, env->GetMethodID(env->GetObjectClass(openSocket), "close", "()V"));
                    Ok(env);
                }
                openSocket = nullptr; // the reading thread deletes the global ref
            }
            status = std::move(text);
            return mine;
        }
    }

    std::string Clean(std::string text) {
        std::erase_if(text, [](unsigned char c) { return std::isspace(c) || c == '@' || c == '#'; });
        while (!text.empty() && text.back() == '/')
            text.pop_back();
        text = text.substr(text.rfind('/') + 1);
        text = text.substr(0, text.find('?'));
        std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return std::tolower(c); });
        bool fits = text.size() >= 2 && text.size() <= 25 && std::all_of(text.begin(), text.end(), [](unsigned char c) { return std::isalnum(c) || c == '_'; });
        return fits ? text : "";
    }

    void Connect(std::string const& channel) {
        auto clean = Clean(channel);
        if (clean.empty()) {
            Stop("That channel name cannot be used");
            RefreshMenus();
            return;
        }
        int mine = Stop("Connecting to " + clean);
        std::thread([clean, mine]() {
            Guard("Reading chat", [&]() { Run(clean, mine); });
            Vm()->DetachCurrentThread(); // Android ends the game when a thread leaves without this
        }).detach();
        RefreshMenus();
    }

    void Disconnect() {
        Stop("Not connected");
        RefreshMenus();
    }

    std::string Status() {
        std::lock_guard guard(lock);
        return status;
    }
}
