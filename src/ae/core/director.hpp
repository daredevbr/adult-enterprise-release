#pragma once
#include "session.hpp"

namespace ae {
struct Frame {
    Id session{};
    size_t segment{};
    double phase{};
    std::array<double, 2> localSeconds{};
    std::string control;
    bool acceptsInput{};
};
class Director {
    Frame frame;
    double last{}, position{};
    bool releasing{}, frozen{}, entering{};
    std::string pendingControl;
public:
    // Confirm control with feedback from the focus/camera owner on the next script update.
    Frame advance(Coordinator&, double now, bool focused, bool held, const std::string& effectiveControl);
};
}
