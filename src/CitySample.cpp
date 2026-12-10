#include "CitySample.h"

#include <cmath>
#include <cstdio>

CitySample::CitySample(wolf::App* app, std::uint32_t seed)
    : Sample(app, "City Design"), m_layout(seed)
{
}

CitySample::~CitySample()
{
}

void CitySample::init()
{
    if(!m_renderer)
        m_renderer.reset(new CityRenderer());
    if(!m_camera)
    {
        m_camera.reset(new CityCamera(m_pApp));
    }
    std::printf("City design ready (seed %u, %zu buildings). WASD move, mouse look, "
                "Shift sprint, R regenerate.\n",
                m_layout.getSeed(), m_layout.getBuildings().size());
}

void CitySample::onExit()
{
    m_camera.reset();
}

void CitySample::update(float dt)
{
    m_clock += dt;
    if(m_pApp->isKeyJustDown('r'))
    {
        m_layout.regenerate(m_layout.getSeed() + 1u);
    }
    m_camera->update(dt, m_layout);
}

void CitySample::render(int width, int height)
{
    if(width <= 0 || height <= 0)
        return;

    const float pi = 3.14159265358979323846f;
    const float fullCycle = 2.0f * pi;
    const float cycleProgress = std::fmod(m_clock * 0.12f, fullCycle) / fullCycle;
    const float daylightDuration = 2.0f / 3.0f;
    const float sunrisePhase = 1.5f * pi;
    const float phase = cycleProgress < daylightDuration
        ? sunrisePhase + pi * cycleProgress / daylightDuration
        : 0.5f * pi + pi * (cycleProgress - daylightDuration) /
          (1.0f - daylightDuration);
    const glm::vec3 sunDirection = glm::normalize(
        glm::vec3(std::sin(phase), std::cos(phase), 0.12f));
    const glm::vec3 moonDirection = -sunDirection;
    const float dayFactor = glm::clamp(0.5f + 0.5f * std::cos(phase), 0.0f, 1.0f);
    const glm::vec3 daySky(0.48f, 0.69f, 0.88f);
    const glm::vec3 nightSky(0.025f, 0.045f, 0.11f);
    const glm::vec3 sky = nightSky * (1.0f - dayFactor) + daySky * dayFactor;
    glClearColor(sky.r, sky.g, sky.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    const glm::vec3 lightDirection = dayFactor > 0.5f ? sunDirection : moonDirection;
    const glm::vec3 sunColor(1.0f, 0.91f, 0.76f);
    const glm::vec3 moonColor(0.38f, 0.52f, 0.86f);
    const glm::vec3 lightColor = moonColor * (1.0f - dayFactor) + sunColor * dayFactor;

    const glm::mat4 view = m_camera->getViewMatrix();
    const glm::mat4 projection = m_camera->getProjectionMatrix(width, height);
    m_renderer->render(m_layout, view, projection, m_camera->getPosition(), dayFactor,
                       sunDirection, moonDirection, lightDirection, lightColor);
}
