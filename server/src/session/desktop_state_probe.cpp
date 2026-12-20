#include "desktop_state.h"

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <thread>

// Reports the desktop state repeatedly so a manual lock/unlock can be observed.
int main(int argc, char** argv) {
    const int seconds = argc > 1 ? std::atoi(argv[1]) : 10;
    bool previous = extdisplay::DesktopIsAccessible();
    std::cout << "accessible=" << previous << std::endl;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        const auto current = extdisplay::DesktopIsAccessible();
        if (current != previous) {
            previous = current;
            std::cout << "changed accessible=" << current << std::endl;
        }
    }
    std::cout << "final accessible=" << previous << std::endl;
    return 0;
}
