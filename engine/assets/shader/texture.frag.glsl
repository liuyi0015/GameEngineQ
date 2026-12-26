#version 450
// SDL GPU 约定：片元采样器位于 set=2，槽位 0 对应 binding=0（配合 SDL_BindGPUFragmentSamplers 槽位 0）。
layout(set = 2, binding = 0) uniform sampler2D texSampler;
layout(location = 0) in vec2 in_uv;
layout(location = 0) out vec4 fragColor;

void main() {
    fragColor = texture(texSampler, in_uv);
}
