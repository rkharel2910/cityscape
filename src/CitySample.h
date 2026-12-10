#pragma once

#include "CityLayout.h"
#include "CityRenderer.h"
#include "CityCamera.h"
#include "../samplefw/Sample.h"

#include <memory>

class CitySample : public Sample
{
public:
    CitySample(wolf::App* app, std::uint32_t seed);
    ~CitySample() override;

    void init() override;
    void onExit() override;
    void update(float dt) override;
    void render(int width, int height) override;

private:
    CityLayout m_layout;
    std::unique_ptr<CityRenderer> m_renderer;
    std::unique_ptr<CityCamera> m_camera;
    float m_clock = 0.0f;
};
