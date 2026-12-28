#pragma once
#include <memory>
#include <string>

class SpoutSender;
class SpoutOutput {
    std::unique_ptr<SpoutSender> sender;
public:
    bool highPerformance=false;
    std::string adapter() const;
    SpoutOutput();
    ~SpoutOutput();
    void stop();
    bool send(unsigned texture, int width, int height, const char* name="sunmuToon");
    std::string name() const;
    bool cpu() const;
};
