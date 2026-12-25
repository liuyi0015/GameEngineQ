#version 450
layout (location = 0) in vec3 Position;
layout(location=1 ) in vec4 incolor;
layout(location=0) out vec4 color;
layout(set=1,binding=0) uniform MVP {
    mat4 model;
    mat4 view;
    mat4 proj;
}mvp;
void main()
{
    vec4 pos= vec4(Position, 1.0);
    gl_Position =mvp.proj*mvp.view*mvp.model*pos;
    color=incolor;
}