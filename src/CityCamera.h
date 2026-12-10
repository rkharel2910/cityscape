#pragma once

#include "CityLayout.h"
#include "../wolf/wolf.h"

class CityCamera
{
public:
    explicit CityCamera(wolf::App* app);
    ~CityCamera();

    void update(float dt, const CityLayout& layout);
    glm::mat4 getViewMatrix() const;
    glm::mat4 getProjectionMatrix(int width, int height) const;
    glm::vec3 getPosition() const { return m_position; }

private:
    bool collides(float x, float z, const CityLayout& layout) const;
    void moveWithCollision(const glm::vec3& displacement, const CityLayout& layout);

    wolf::App* m_app;
    glm::vec3 m_position;
    float m_yaw;
    float m_pitch;
    bool m_invertY;
    double m_lastMouseX;
    double m_lastMouseY;
    bool m_haveMousePosition;
};
