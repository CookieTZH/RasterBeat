#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include "community/Room.hpp"
#include <algorithm>
#include <array>
#include <fstream>
#include <random>
#include <sstream>
#include <vector>

namespace rb::community {
namespace {
bool privateIp(const in_addr& ip) {
    auto n = ntohl(ip.s_addr);
    return (n >> 24) == 127 || (n >> 24) == 10 || (n >> 20) == 0xac1 || (n >> 16) == 0xc0a8;
}
bool nonblocking(SOCKET s) {
    u_long on = 1;
    return ioctlsocket(s, FIONBIO, &on) == 0;
}
void drop(SOCKET& s) {
    if (s != INVALID_SOCKET) closesocket(s);
    s = INVALID_SOCKET;
}
}

// Content identity, not a path: the same package may be installed under different names.
std::uint64_t matchId(const std::filesystem::path& chart, const std::filesystem::path& audio, int difficulty) {
    std::uint64_t h = 14695981039346656037ULL ^ difficulty;
    std::array<char, 32768> buf;
    for (auto file : {chart, audio}) {
        std::ifstream in(file, std::ios::binary);
        std::uint64_t length = 0;
        while (in) {
            in.read(buf.data(), buf.size());
            length += in.gcount();
            for (int i = 0; i < in.gcount(); ++i) h = (h ^ static_cast<unsigned char>(buf[i])) * 1099511628211ULL;
        }
        if (!length || !in.eof()) return 0;
        h = (h ^ length) * 1099511628211ULL;
    }
    return h;
}

struct Room::Link {
    SOCKET listener = INVALID_SOCKET, socket = INVALID_SOCKET;
    bool wsa = false, host = false;
    std::uint64_t chart = 0;
    double lastRead = 0, nextSend = 0, ping = 0;
    int step = 0;
    std::string rx, tx;
    ~Link() { drop(socket); drop(listener); if (wsa) WSACleanup(); }
};
Room::Room() = default;
Room::~Room() = default;
void Room::close() {
    link_.reset(); phase_ = Phase::Idle; message_.clear(); peer_ = {}; pin_ = 0; start_ = 0;
}
bool Room::fail(const char* message) {
    link_.reset(); phase_ = Phase::Closed; message_ = message;
    return false;
}
bool Room::validAddress(const std::string& address) {
    in_addr ip{};
    return address.size() <= 15 && address.find('\0') == std::string::npos &&
        inet_pton(AF_INET, address.c_str(), &ip) == 1 && privateIp(ip);
}
std::string Room::localAddresses() {
    ULONG bytes = 0;
    if (GetIpAddrTable(nullptr, &bytes, FALSE) != ERROR_INSUFFICIENT_BUFFER) return {};
    std::vector<unsigned char> buf(bytes);
    auto table = reinterpret_cast<MIB_IPADDRTABLE*>(buf.data());
    std::string addresses;
    if (GetIpAddrTable(table, &bytes, FALSE) == NO_ERROR) {
        for (DWORD i = 0; i < table->dwNumEntries; ++i) {
            in_addr ip{}; ip.s_addr = table->table[i].dwAddr;
            char text[INET_ADDRSTRLEN];
            if (privateIp(ip) && ntohl(ip.s_addr) >> 24 != 127 && inet_ntop(AF_INET, &ip, text, sizeof text)) {
                if (!addresses.empty()) addresses += " / ";
                addresses += text;
            }
        }
    }
    return addresses;
}
bool Room::open(std::uint64_t chart, double now) {
    close();
    if (!chart) return fail("无法读取完整谱面和音频");
    link_ = std::make_unique<Link>();
    WSADATA data{};
    if (WSAStartup(MAKEWORD(2,2), &data)) return fail("网络初始化失败");
    auto& l = *link_;
    l.wsa = true; l.chart = chart; l.lastRead = now;
    l.socket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (l.socket == INVALID_SOCKET || !nonblocking(l.socket)) return fail("无法创建网络连接");
    return true;
}
bool Room::host(std::uint64_t chart, double now, unsigned short port) {
    if (!open(chart, now)) return false;
    auto& l = *link_;
    l.host = true; std::swap(l.socket, l.listener);
    sockaddr_in addr{}; addr.sin_family = AF_INET; addr.sin_port = htons(port);
    BOOL exclusive = TRUE;
    setsockopt(l.listener, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<char*>(&exclusive), sizeof exclusive);
    if (bind(l.listener, reinterpret_cast<sockaddr*>(&addr), sizeof addr) || listen(l.listener, 1))
        return fail("开房失败，请检查端口是否已被占用");
    std::random_device rng;
    pin_ = std::uniform_int_distribution<int>(100000,999999)(rng);
    phase_ = Phase::Listening; message_ = "等待好友加入";
    return true;
}
bool Room::join(std::uint64_t chart, const std::string& address, int pin, double now, unsigned short port) {
    if (!open(chart, now)) return false;
    if (!validAddress(address) || pin < 100000 || pin > 999999) return fail("请填写局域网 IPv4 地址和六位房间码");
    pin_ = pin;
    sockaddr_in addr{}; addr.sin_family = AF_INET; addr.sin_port = htons(port);
    inet_pton(AF_INET, address.c_str(), &addr.sin_addr);
    if (connect(link_->socket, reinterpret_cast<sockaddr*>(&addr), sizeof addr) && WSAGetLastError() != WSAEWOULDBLOCK)
        return fail("无法连接房主");
    phase_ = Phase::Connecting; message_ = "正在连接房主";
    return true;
}

// Non-blocking TCP, bounded line frames. Preload audio before calling host/join.
// Use an RTT probe instead of comparing system clocks on different machines.
void Room::tick(double now, Progress local) {
    if (!link_) return;
    auto& l = *link_;
    if (now - l.lastRead > (phase_ == Phase::Listening ? 300 : 10)) { fail("连接超时，请重新开房"); return; }
    if (phase_ == Phase::Listening) {
        sockaddr_in peer{}; int n = sizeof peer;
        l.socket = accept(l.listener, reinterpret_cast<sockaddr*>(&peer), &n);
        if (l.socket == INVALID_SOCKET) return;
        if (!privateIp(peer.sin_addr) || !nonblocking(l.socket)) { drop(l.socket); return; }
        drop(l.listener); l.lastRead = now; phase_ = Phase::Matching; message_ = "核对房间码、谱面和音频";
    } else if (phase_ == Phase::Connecting) {
        fd_set write, err; FD_ZERO(&write); FD_ZERO(&err); FD_SET(l.socket,&write); FD_SET(l.socket,&err);
        timeval wait{};
        int n = select(0,nullptr,&write,&err,&wait);
        if (!n) return;
        if (n < 0 || FD_ISSET(l.socket,&err)) { fail("连接失败，请检查地址和防火墙"); return; }
        phase_ = Phase::Matching; message_ = "核对房间码、谱面和音频";
        l.tx = "RB1 " + std::to_string(pin_) + " " + std::to_string(l.chart) + "\n";
    }
    char buf[768];
    int n = recv(l.socket, buf, sizeof buf, 0);
    if (!n || (n < 0 && WSAGetLastError() != WSAEWOULDBLOCK)) { fail("对方已离开房间"); return; }
    if (n > 0) l.rx.append(buf, n);
    while (true) {
        auto end = l.rx.find('\n');
        if (std::min(end, l.rx.size()) > 96) { fail("对方数据异常"); return; }
        if (end == std::string::npos) break;
        std::istringstream line(l.rx.substr(0,end)); l.rx.erase(0,end+1);
        std::string cmd, extra; line >> cmd;
        l.lastRead = now;
        if (phase_ == Phase::Matching && l.host && !l.step && cmd == "RB1") {
            int pin; std::uint64_t chart;
            if (!(line >> pin >> chart) || pin != pin_ || chart != l.chart) {
                send(l.socket,"DENY\n",5,0); fail("房间码、谱面或音频不匹配"); return;
            }
            l.tx = "PING\n"; l.ping = now; l.step = 1;
        } else if (phase_ == Phase::Matching && !l.host && !l.step && cmd == "PING") {
            l.tx = "PONG\n"; l.step = 1;
        } else if (phase_ == Phase::Matching && l.host && l.step && cmd == "PONG") {
            const int delay = std::clamp(static_cast<int>((now-l.ping)*500),0,500);
            l.tx = "GO " + std::to_string(3000-delay) + "\n";
            start_ = now + 3; phase_ = Phase::Countdown;
        } else if (phase_ == Phase::Matching && !l.host && l.step && cmd == "GO") {
            int ms;
            if (!(line >> ms) || ms < 2500 || ms > 3000) { fail("倒计时异常"); return; }
            start_ = now + ms * .001; phase_ = Phase::Countdown;
        } else if ((phase_ == Phase::Live || phase_ == Phase::Countdown) && cmd == "P") {
            Progress p;
            if (!(line >> p.score >> p.combo >> p.permille >> p.finished) || p.score < 0 || p.score > 1000000 ||
                p.combo < 0 || p.combo > 10000000 || p.permille < 0 || p.permille > 1000) { fail("进度数据异常"); return; }
            peer_ = p;
        } else { fail(cmd == "DENY" ? "房间码、谱面或音频不匹配" : "对方版本或状态不匹配"); return; }
        if (line >> extra) { fail("对方数据异常"); return; }
    }
    if (phase_ == Phase::Countdown && now >= start_) phase_ = Phase::Live;
    if (phase_ == Phase::Live && now >= l.nextSend && l.tx.empty()) {
        l.tx = "P " + std::to_string(local.score) + " " + std::to_string(local.combo) + " " +
            std::to_string(local.permille) + (local.finished ? " 1\n" : " 0\n");
        l.nextSend = now + .1;
    }
    if (!l.tx.empty()) {
        int sent = send(l.socket,l.tx.data(),static_cast<int>(l.tx.size()),0);
        if (sent > 0) l.tx.erase(0,sent);
        else if (WSAGetLastError() != WSAEWOULDBLOCK) fail("连接已断开");
    }
}
} // namespace rb::community
