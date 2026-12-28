#pragma once

#include <functional>
#include <string>

// The streamer's own Twitch login, through Beat Surgeon's server like on PC.
// Needed for channel points, follows, chat replies and supporter commands.
namespace Surgeon::Account {
    void Start();
    void SignIn();
    void SignOut();
    std::string Status();
    bool SignedIn();
    // The name of the signed in channel, or empty
    std::string Login();
    // The streamer supports Beat Surgeon
    bool Supporter();
    // Asks the server if a viewer does. The answer comes back on the main thread.
    void AskSupporter(std::string userId, std::function<void(bool)> answer);
    // Brings the channel point rewards in line with the settings. Main thread only.
    // They have their own names, so the PC mod's rewards are left alone.
    void SyncRewards(bool changed);
    void Say(std::string message);
    // The player left the game or came back. Rewards are off while nobody can see them.
    void Away(bool away);
    void Quit();
}
