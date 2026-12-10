#include "CityCamera.h"

#include <algorithm>
#include <cmath>

namespace
{
const float PLAYER_RADIUS = 0.45f;
const float PLAYER_EYE_HEIGHT = 1.7f;
const float WORLD_LIMIT = 58.0f;
}

CityCamera::CityCamera(wolf::App* app)
    : m_app(app),
      m_position(0.0f, PLAYER_EYE_HEIGHT, 0.0f),
      m_yaw(-1.57079632679f),
      m_pitch(0.0f),
      m_invertY(false),
      m_lastMouseX(0.0),
      m_lastMouseY(0.0),
      m_haveMousePosition(false)
{
    GLFWwindow* window = m_app->getWindow();
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    if(glfwRawMouseMotionSupported())
        glfwSetInputMode(window, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
}

CityCamera::~CityCamera()
{
    GLFWwindow* window = m_app->getWindow();
    if(window)
    {
        if(glfwRawMouseMotionSupported())
            glfwSetInputMode(window, GLFW_RAW_MOUSE_MOTION, GLFW_FALSE);
        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
    }
}

void CityCamera::update(float dt, const CityLayout& layout)
{
    if(m_app->isKeyJustDown('i'))
        m_invertY = !m_invertY;

    double mouseX = 0.0;
    double mouseY = 0.0;
    glfwGetCursorPos(m_app->getWindow(), &mouseX, &mouseY);
    if(m_haveMousePosition)
    {
        const float sensitivity = 0.0025f;
        m_yaw += static_cast<float>(mouseX - m_lastMouseX) * sensitivity;
        const float yDirection = m_invertY ? 1.0f : -1.0f;
        m_pitch += static_cast<float>(mouseY - m_lastMouseY) * sensitivity * yDirection;
        m_pitch = glm::clamp(m_pitch, -1.50f, 1.50f);
    }
    m_lastMouseX = mouseX;
    m_lastMouseY = mouseY;
    m_haveMousePosition = true;

    const glm::vec3 forward(std::cos(m_yaw), 0.0f, std::sin(m_yaw));
    const glm::vec3 right(-forward.z, 0.0f, forward.x);
    glm::vec3 movement(0.0f);
    if(m_app->isKeyDown('w')) movement += forward;
    if(m_app->isKeyDown('s')) movement -= forward;
    if(m_app->isKeyDown('d')) movement += right;
    if(m_app->isKeyDown('a')) movement -= right;

    const float safeDt = glm::clamp(dt, 0.0f, 0.1f);
    const float speed = m_app->isKeyDown(GLFW_KEY_LEFT_SHIFT) ? 15.0f : 7.0f;
    if(glm::length(movement) > 0.0f)
    {
        movement = glm::normalize(movement);
        moveWithCollision(movement * speed * safeDt, layout);
    }

    const float verticalInput = (m_app->isKeyDown('f') ? 1.0f : 0.0f) -
                                (m_app->isKeyDown('g') ? 1.0f : 0.0f);
    m_position.y = std::max(
        PLAYER_EYE_HEIGHT, m_position.y + verticalInput * speed * safeDt);
}

glm::mat4 CityCamera::getViewMatrix() const
{
    const float cosPitch = std::cos(m_pitch);
    const glm::vec3 direction(cosPitch * std::cos(m_yaw),
                              std::sin(m_pitch),
                              cosPitch * std::sin(m_yaw));
    return glm::lookAt(m_position, m_position + direction, glm::vec3(0.0f, 1.0f, 0.0f));
}

glm::mat4 CityCamera::getProjectionMatrix(int width, int height) const
{
    const float aspect = static_cast<float>(width) / static_cast<float>(height);
    return glm::perspective(glm::radians(70.0f), aspect, 0.1f, 250.0f);
}

bool CityCamera::collides(float x, float z, const CityLayout& layout) const
{
    if(x < -WORLD_LIMIT || x > WORLD_LIMIT || z < -WORLD_LIMIT || z > WORLD_LIMIT)
        return true;

    const std::vector<CityBuilding>& buildings = layout.getBuildings();
    for(std::size_t i = 0; i < buildings.size(); ++i)
    {
        const CityBuilding& building = buildings[i];
        const float halfWidth = building.size.x * 0.5f + PLAYER_RADIUS;
        const float halfDepth = building.size.z * 0.5f + PLAYER_RADIUS;
        if(std::fabs(x - building.position.x) < halfWidth &&
           std::fabs(z - building.position.z) < halfDepth &&
           building.size.y > 0.0f)
            return true;
    }
    return false;
}

void CityCamera::moveWithCollision(const glm::vec3& displacement, const CityLayout& layout)
{
    const float nextX = m_position.x + displacement.x;
    if(!collides(nextX, m_position.z, layout))
        m_position.x = nextX;

    const float nextZ = m_position.z + displacement.z;
    if(!collides(m_position.x, nextZ, layout))
        m_position.z = nextZ;
}
