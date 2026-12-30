#pragma once
#ifdef _WIN32
#include <string>
#include <vector>

struct IconUpdate {
    unsigned status = 0;
    unsigned waitSeconds = 120;
};
IconUpdate updateApplicationIcon(std::string const& id, std::vector<unsigned char> const& png);
#endif
