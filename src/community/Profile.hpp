#pragma once

#include <filesystem>
#include <map>
#include <memory>
#include <string>

namespace rb::community {

enum class TapState { Offline, Requesting, Waiting, Authorized, Failed };

struct TapStatus {
    TapState state = TapState::Offline;
    std::string message;   // UTF-8, ready for display
    std::string qrUrl;     // Waiting only: encode locally as a QR code. Never log or persist.
};

class Profile {
public:
    // Only the local baseline and personal bests are saved, never TapTap data.
    bool load(const std::filesystem::path& file);
    bool save(const std::filesystem::path& file) const;
    [[nodiscard]] double base() const noexcept { return base_; }
    [[nodiscard]] double rating() const noexcept;
    void setBase(double value);
    void record(const std::string& key, double difficulty, double accuracy); // song+difficulty ID, ACC 0..1

    // Nonblocking, single UI thread. Uses RasterBeat's own public application ID
    // (RASTERBEAT_TAPTAP_CLIENT_ID if omitted). Authorization does not sync RKS.
    void connectTapTap(const std::string& clientId = {});
    [[nodiscard]] TapStatus tapStatus() const;
    void disconnectTapTap();

private:
    struct Best { double score = 0.0; double perfect = 0.0; };
    double base_ = 0.0;
    std::map<std::string, Best> bests_;
    struct Login;
    std::shared_ptr<Login> login_;
};

} // namespace rb::community
