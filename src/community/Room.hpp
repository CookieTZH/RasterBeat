#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

namespace rb::community {

// Only match status crosses the connection. Each machine judges its own inputs.
struct Progress {
    int score = 0, combo = 0, permille = 0;
    bool finished = false;
};

enum class Phase { Idle, Listening, Connecting, Matching, Countdown, Live, Closed };

class Room {
public:
    Room();
    ~Room();
    void close();
    bool host(std::uint64_t chart, double now, unsigned short port = 38642);
    bool join(std::uint64_t chart, const std::string& address, int pin, double now, unsigned short port = 38642);
    void tick(double now, Progress local);
    Phase phase() const { return phase_; }
    const std::string& message() const { return message_; }
    const Progress& peer() const { return peer_; }
    int pin() const { return pin_; }
    double startAt() const { return start_; }
    bool active() const { return phase_ != Phase::Idle && phase_ != Phase::Closed; }
    static bool validAddress(const std::string& address);
    static std::string localAddresses();
private:
    struct Link;
    std::unique_ptr<Link> link_;
    Phase phase_ = Phase::Idle;
    std::string message_;
    Progress peer_;
    int pin_ = 0;
    double start_ = 0;
    bool fail(const char* message);
    bool open(std::uint64_t chart, double now);
};

std::uint64_t matchId(const std::filesystem::path& chart, const std::filesystem::path& audio, int difficulty);
inline bool belowRecommendation(int ramMiB, int cores) { return ramMiB < 7680 || cores < 4; }
} // namespace rb::community
