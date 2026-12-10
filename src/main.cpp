#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <string>
#include "../wolf/wolf.h"
#include "CitySample.h"

class CityApp : public wolf::App
{
public:
    explicit CityApp(std::uint32_t citySeed)
        : wolf::App("City Design"), m_citySample(this, citySeed)
    {
        m_citySample.init();
    }

    ~CityApp() override
    {
        m_citySample.onExit();
    }

    void update(float dt) override
    {
        m_citySample.update(dt);
    }

    void render() override
    {
        m_citySample.render(m_width, m_height);
    }

private:
    CitySample m_citySample;
};

int main(int argc, char** argv) {
    std::uint32_t seed = 1u;
    for(int i = 1; i + 1 < argc; ++i)
    {
        if(std::string(argv[i]) == "--seed")
        {
            char* end = nullptr;
            const unsigned long parsed = std::strtoul(argv[i + 1], &end, 10);
            if(end != argv[i + 1] && *end == '\0' && parsed <= 0xfffffffful)
                seed = static_cast<std::uint32_t>(parsed);
            else
                std::fprintf(stderr, "Invalid --seed value: %s\n", argv[i + 1]);
            ++i;
        }
    }

    CityApp app(seed);
    app.run();
}
