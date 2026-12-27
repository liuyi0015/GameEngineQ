#version 450
// 2D 精灵共享单位四边形：顶点位置在 [0,1] 局部单位坐标内，乘实体变换与投影视图矩阵后输出。
// uvRect = (u0, v0, du, dv)：材质 passRecipeMap["uv_rect"] 可指定源 UV 裁剪矩形，默认 (0,0,1,1) 即整张图。
layout(location = 0) in vec2 Position;
layout(location = 1) in vec2 vert_uv;

// SDL GPU 约定：顶点 uniform buffer 位于 set=1，槽位 0 对应 binding=0（配合 SDL_PushGPUVertexUniformData 槽位 0）。
layout(set = 1, binding = 0) uniform Transform2DUniform {
    mat4 mvp;
    vec4 uvRect;
} u;

layout(location = 0) out vec2 out_uv;

void main() {
    gl_Position = u.mvp * vec4(Position, 0.0, 1.0);
    out_uv = u.uvRect.xy + vert_uv * u.uvRect.zw;
}
