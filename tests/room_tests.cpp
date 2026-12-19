#include "community/Room.hpp"
#include <chrono>
#include <iostream>
#include <thread>
using namespace rb::community;
#define CHECK(expr) do { if (!(expr)) { std::cerr << "failed: " #expr << '\n'; return 1; } } while (0)
int main() {
    CHECK(belowRecommendation(4096, 8) && belowRecommendation(8192, 2) && !belowRecommendation(8192, 4));
    CHECK(Room::validAddress("192.168.3.1") && Room::validAddress("172.16.2.5"));
    CHECK(!Room::validAddress("example.org") && !Room::validAddress("1.2.3.4"));
    auto id = matchId("src/community/Room.cpp", "src/community/Room.hpp", 2);
    CHECK(id && id != matchId("src/community/Room.cpp", "src/community/Room.hpp", 3));
    CHECK(!matchId("missing.file", "src/community/Room.hpp", 2));
    Room host, guest;
    constexpr int port = 39862;
    for (int mode : {0,1,2}) {
        CHECK(host.host(id, 0, port));
        int pin = host.pin();
        CHECK(guest.join(id + (mode == 1), "127.0.0.1", mode == 0 ? (pin == 100000 ? 100001 : pin-1) : pin, 0, port));
        for (int i=0;i<600;++i) {
            double t=i*.01;
            host.tick(t,{999900,125,990,true}); guest.tick(t,{800000,43,899,false});
            if ((!host.active() && !guest.active()) || (host.peer().score && guest.peer().finished)) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        if (mode != 2) { CHECK(host.phase()==Phase::Closed && guest.phase()==Phase::Closed); continue; }
        CHECK(host.phase()==Phase::Live && guest.phase()==Phase::Live);
        CHECK(std::abs(host.startAt()-guest.startAt()) < .1);
        CHECK(host.peer().score==800000 && host.peer().combo==43 && host.peer().permille==899);
        CHECK(guest.peer().finished && guest.peer().score==999900);
        host.close(); guest.tick(17,{}); CHECK(!guest.active());
    }
    CHECK(host.host(id,0,port)); host.tick(301,{}); CHECK(!host.active());
    std::cout << "LAN loopback, wrong room, chart mismatch, progress, disconnect and timeout passed\n";
}
