uniform vec3 u_color;
uniform vec3 u_cameraPosition;
uniform vec3 u_lightDirection;
uniform vec3 u_lightColor;
uniform float u_dayFactor;
uniform float u_useTexture;
uniform float u_facade;
uniform float u_roadAxis;
uniform float u_emissive;
uniform float u_useVertexColor;
uniform sampler2D u_diffuseTex;

in vec3 v_worldPosition;
in vec3 v_normal;
in vec2 v_uv;
in vec4 v_color;
in vec2 v_data;
out vec4 PixelColor;

void main()
{
    vec3 normal = v_normal;
    float normalLengthSquared = dot(normal, normal);
    if(normalLengthSquared > 1.0e-6 && normalLengthSquared < 1.0e20)
        normal *= inversesqrt(normalLengthSquared);
    else
    {
        normal = cross(dFdx(v_worldPosition), dFdy(v_worldPosition));
        normalLengthSquared = dot(normal, normal);
        if(normalLengthSquared > 1.0e-6 && normalLengthSquared < 1.0e20)
            normal *= inversesqrt(normalLengthSquared);
        else
            normal = vec3(0.0, 1.0, 0.0);
    }

    vec3 baseColor = u_color;
    if(u_useVertexColor > 0.5)
        baseColor *= v_color.rgb;
    if(u_useTexture > 0.5)
        baseColor *= pow(max(texture(u_diffuseTex, v_uv).rgb, vec3(0.0)), vec3(2.2));
    else if(u_facade > 0.5 || (u_useVertexColor > 0.5 && v_color.a > 0.5))
    {
        vec2 cell = fract(v_uv * vec2(5.0, 12.0));
        float window = step(0.16, cell.x) * step(cell.x, 0.84) *
                       step(0.10, cell.y) * step(cell.y, 0.88);
        baseColor *= mix(0.60, 1.12, window);
        baseColor += window * (1.0 - u_dayFactor) * vec3(0.42, 0.34, 0.14);
    }
    if(u_roadAxis > 0.5)
    {
        vec2 cell = floor(v_worldPosition.xz * 4.0);
        float grain = fract(sin(dot(cell, vec2(12.9898, 78.233))) * 43758.5453);
        baseColor *= 0.88 + grain * 0.18;
        float across = u_roadAxis < 1.5 ? v_uv.x : v_uv.y;
        float along = u_roadAxis < 1.5 ? v_worldPosition.z : v_worldPosition.x;
        float dash = 1.0 - step(0.34, fract((along + 2.0) / 12.0));
        float marking = step(abs(across - 0.5), 0.015) * dash *
                        step(0.85, normal.y);
        baseColor = mix(baseColor, vec3(0.86, 0.78, 0.52), marking * 0.8);
    }

    vec3 viewVector = u_cameraPosition - v_worldPosition;
    float viewLengthSquared = dot(viewVector, viewVector);
    vec3 viewDirection = viewLengthSquared > 1.0e-6
        ? viewVector * inversesqrt(viewLengthSquared)
        : vec3(0.0, 0.0, 1.0);
    vec3 lightDirection = normalize(u_lightDirection);
    vec3 halfVector = lightDirection + viewDirection;
    float halfVectorLengthSquared = dot(halfVector, halfVector);
    vec3 halfDirection = halfVectorLengthSquared > 1.0e-6
        ? halfVector * inversesqrt(halfVectorLengthSquared)
        : normal;

    float hemisphere = normal.y * 0.5 + 0.5;
    vec3 skyAmbient = mix(vec3(0.035, 0.055, 0.11), vec3(0.50, 0.62, 0.78), u_dayFactor);
    vec3 groundAmbient = mix(vec3(0.045, 0.043, 0.052), vec3(0.19, 0.18, 0.16), u_dayFactor);
    vec3 ambient = mix(groundAmbient, skyAmbient, hemisphere);

    float diffuse = max(dot(normal, lightDirection), 0.0);
    vec3 diffuseLight = u_lightColor * diffuse * mix(0.12, 0.66, u_dayFactor);
    float specularPower = mix(20.0, 48.0, u_dayFactor);
    float specular = pow(max(dot(normal, halfDirection), 0.0), specularPower);
    float specularStrength = u_useVertexColor > 0.5 ? 0.16 : 0.055;
    vec3 lit = baseColor * (ambient + diffuseLight);
    lit += u_lightColor * specular * specularStrength * mix(0.28, 1.0, u_dayFactor);

    float rim = pow(1.0 - max(dot(normal, viewDirection), 0.0), 3.0) * 0.025;
    lit += vec3(rim) * mix(0.5, 1.0, u_dayFactor);
    float emissive = u_useVertexColor > 0.5 ? v_data.x : u_emissive;
    lit += baseColor * emissive * (1.0 - u_dayFactor * 0.55);
    vec3 displayColor = pow(max(lit, vec3(0.0)), vec3(1.0 / 2.2));
    PixelColor = vec4(displayColor, 1.0);
}
