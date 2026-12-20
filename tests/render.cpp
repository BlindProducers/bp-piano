#include "Piano.h"
#include <iostream>
#include <cstdio>
#include <string>
#include <chrono>
#include <cmath>
#include <algorithm>
int main(int argc, char **argv) {
    bppiano::Piano piano;
    float rate = argc > 1 ? std::stof(argv[1]) : 48000;
    piano.setup(rate);
    int now = 0, t, c, id;
    float value, l[128], r[128], y[256], peak = 0;
    double seconds = 0;
    using Clock = std::chrono::steady_clock;
    while (std::cin >> t >> c >> id >> value) {
        while (now < t) {
            int n = std::min(t - now, 128);
            auto start = Clock::now();
            piano.render(l, r, n);
            seconds += std::chrono::duration<double>(Clock::now() - start).count();
            for (int i = 0; i < n; ++i) {
                y[i * 2] = l[i];
                y[i * 2 + 1] = r[i];
                if (!std::isfinite(l[i] + r[i]))
                    return 2;
                peak = std::max({peak, std::abs(l[i]), std::abs(r[i])});
            }
            std::fwrite(y, 8, n, stdout);
            now += n;
        }
        if (c == 1)
            piano.noteOn(id, value / 127);
        if (c == 2)
            piano.noteOff(id, value / 127);
        if (c == 3)
            piano.set(id, value);
        if (c == 4)
            piano.reset();
    }
    std::cerr << now / rate << "s, peak " << peak << ", render time " << 100 * seconds * rate / now << "%\n";
}
