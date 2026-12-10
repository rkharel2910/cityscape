uniform mat4 u_projection;
uniform mat4 u_view;
uniform mat4 u_model;
uniform mat3 u_normalMatrix;
uniform float u_useInstance;

in vec4 a_position;
in vec3 a_normal;
in vec2 a_uv1;
in vec4 a_color;
in vec2 a_uv2;
in vec4 a_uv3;
in vec4 a_uv4;
in vec4 a_uv5;
in vec4 a_uv6;

out vec3 v_worldPosition;
out vec3 v_normal;
out vec2 v_uv;
out vec4 v_color;
out vec2 v_data;

void main()
{
    mat4 model = u_model;
    if(u_useInstance > 0.5)
        model = mat4(a_uv3, a_uv4, a_uv5, a_uv6);

    vec4 worldPosition = model * a_position;
    v_worldPosition = worldPosition.xyz;
    if(u_useInstance > 0.5)
        v_normal = normalize(a_normal / vec3(model[0][0], model[1][1], model[2][2]));
    else
        v_normal = u_normalMatrix * a_normal;
    v_uv = a_uv1;
    v_color = a_color;
    v_data = a_uv2;
    gl_Position = u_projection * u_view * worldPosition;
}
