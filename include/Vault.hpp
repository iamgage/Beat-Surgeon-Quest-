#pragma once

#include <optional>
#include <string>

// Keeps the Twitch login encrypted on the headset. The key lives in the Android Keystore and can't be read out,
// not even by this mod. File: version (1 byte), IV (12), AES-256-GCM text and tag (16).
namespace Surgeon::Vault {
    // False when it could not be encrypted. It is never written in plain text instead.
    bool Write(std::string const& secret);
    // Empty when there is nothing, or when the key is gone and it can't be read any more (the file is then deleted)
    std::optional<std::string> Read();
    void Clear();
    // Overwrites a text that is no longer needed
    void Wipe(std::string& secret);
}
