//
// Created by abc17 on 2026/8/20.
//

#ifndef GAMEENGINEQ_SOFTRENDERER_H
#define GAMEENGINEQ_SOFTRENDERER_H
#include <algorithm>
#include <any>
#include <array>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

#include "glm/glm.hpp"
#include "glm/detail/type_vec3.hpp"
#include "SDL3/SDL_render.h"
#include "SDL3/SDL_surface.h"
#include "SDL3/SDL_video.h"


class ColorBuffer{
public:
    std::vector<glm::vec4>data;
    int width,height;
    ColorBuffer(int w,int h):width(w),height(h),data(w*h){}
    //surface格式可以随便，不一定raba8888，以便支持各种图片
    ColorBuffer(SDL_Surface* surface):width(surface->w),height(surface->h),data(surface->w*surface->h){
        uint8_t r,g,b,a;
        for (int j=0;j<surface->h;j++){
            uint8_t* row = static_cast<uint8_t*>(surface->pixels) + j * surface->pitch;
            for (int i=0;i<surface->w;i++){
                uint32_t pixel = *reinterpret_cast<uint32_t*>(row + i*4);
                SDL_GetRGBA(pixel, SDL_GetPixelFormatDetails(surface->format),NULL, &r, &g, &b, &a);
                glm::vec4 color = {
                    r / 255.0f,
                    g / 255.0f,
                    b / 255.0f,
                    a / 255.0f
                };
                set(i, j, color);
            }
        }
    }
    [[nodiscard]] glm::vec4 at(int x,int y) const{
        if (width <= 0 || height <= 0) return glm::vec4(0.0f);
        if (x>=width) x=width-1;
        if (y>=height) y=height-1;
        if (x<0) x=0;
        if (y<0) y=0;
        return data[y*width+x];
    }
    void set(int x,int y,glm::vec4 color) {
        if (x < 0 || y < 0 || x >= width || y >= height) return;
        data[y*width+x]=color;
    }
    void clear(const glm::vec4 color={0,0,0,1}) {
        std::fill(data.begin(),data.end(),color);
    }
    [[nodiscard]] SDL_Surface* toSurface(SDL_PixelFormat format=SDL_PIXELFORMAT_RGBA8888) const {
        SDL_Surface* surface = SDL_CreateSurface(width,height,format);
        for (int i=0;i<width;i++) {
            for (int j=0;j<height;j++) {
                glm::vec4 c = at(i,j);
                uint8_t rr = static_cast<uint8_t>(std::clamp(c.r,0.0f,1.0f) * 255.0f);
                uint8_t gg = static_cast<uint8_t>(std::clamp(c.g,0.0f,1.0f) * 255.0f);
                uint8_t bb = static_cast<uint8_t>(std::clamp(c.b,0.0f,1.0f) * 255.0f);
                uint8_t aa = static_cast<uint8_t>(std::clamp(c.a,0.0f,1.0f) * 255.0f);
                uint32_t px = SDL_MapSurfaceRGBA(surface, rr, gg, bb, aa);
                uint8_t* row = static_cast<uint8_t*>(surface->pixels) + j * surface->pitch;
                *reinterpret_cast<uint32_t*>(row + i*4) = px;
            }
        }
        return surface;
    }
    // 离屏渲染落盘：把像素缓冲编码为 PNG 文件（纯 CPU 操作，无需窗口或 GPU 设备）。成功返回 true。
    bool savePng(const std::string& path) const;
};

struct Uniform {//一次绘制中全局不变的数据
    // 片元参数（对应材质 passRecipeMap["frag_params"]，2D 用前 8 个 float，3D 用全部 16 个 float）
    std::array<float, 16> fragParams{};
    //虚析构才能调用子类的析构
    virtual ~Uniform() = default;
};

struct VertexShaderOutput {
    glm::vec4 pos{0.0f};//x,y,深度,w
    glm::vec2 uv{0.0f};
    glm::vec4 color{1.0f};
    glm::vec3 normal{0.0f};
    glm::vec3 worldPos{0.0f};
    float viewDepth = 0.0f;
};
struct FragmentAttrib {
    glm::vec4 viewPos{0.0f};
    glm::vec4 color{1.0f};
    glm::vec2 uv{0.0f};
    glm::vec3 normal{0.0f};
    glm::vec3 worldPos{0.0f};
    float viewDepth = 0.0f;
};

class IShader {
public:
    virtual ~IShader() = default;
    virtual VertexShaderOutput* vertexShader(const std::any& in, const Uniform* uniform)=0;
    virtual glm::vec4 fragmentShader(const FragmentAttrib* in, const Uniform* uniform)=0;
};
struct VertexBuffer{
    std::vector<std::any> vertices;
};
struct IndiceBuffer {
    std::vector<glm::ivec3> indices;
};
struct UniformBuffer {
    std::vector<Uniform*> uniforms;
};
struct  RenderPass {
public:
    ColorBuffer* cur_target;
    unsigned long long vert_buffer_offset;
    unsigned long long index_buffer_offset;
    unsigned long long uniform_buffer_offset;
    IShader* cur_shader=nullptr;
    bool edgeMode=false;
    bool depthTest=true; // 2D 精灵按 z_order 画家算法叠放时应设为 false（同 GPU 2D 无深度目标）
};
/**
 * 只画三角形，每个独立占3顶点
 * 总是使用索引绘制
 */
class SoftGPU {
private:
    SDL_Window* window;
    // 深度缓冲按当前渲染目标尺寸动态分配（替代原先固定 10000x10000、常驻 400MB 的全局数组）。
    std::vector<float> depthBuffer;
public:
    // window 为 nullptr 时为纯离屏模式（无窗口/无图形环境可用），swapchain 按 fallback 尺寸创建
    SoftGPU(SDL_Window* window, int fallbackW = 640, int fallbackH = 480):window(window){
        if (window != nullptr) {
            SDL_SetWindowSurfaceVSync(window,1);
            int w = 0, h = 0;
            SDL_GetWindowSize(window, &w, &h);
            if (w <= 0 || h <= 0) { w = fallbackW; h = fallbackH; }
            swapchain_texture=new ColorBuffer(w,h);
        } else {
            swapchain_texture = new ColorBuffer(std::max(1, fallbackW), std::max(1, fallbackH));
        }
    };
    ~SoftGPU();
    ColorBuffer* swapchain_texture;
    std::unordered_map<std::string,ColorBuffer*> render_targets_mapping;
    std::unordered_map<std::string,IShader*> pipelines_mapping;
    std::vector<VertexBuffer*> vert_buffers;
    std::vector<IndiceBuffer*> index_buffers;
    std::vector<UniformBuffer*>uniform_buffers;
    RenderPass cur_render_pass={nullptr,0x3f3f3f3f,0x3f3f3f3f,0x3f3f3f3f};
    void drawcall(unsigned long long triangle_offset, unsigned long long triangle_count,
                  unsigned long long vert_offset, unsigned long long uniform_offset);
    void present();

    void BeginRenderPass(RenderPass render_pass);
};

#endif //GAMEENGINEQ_SOFTRENDERER_H
