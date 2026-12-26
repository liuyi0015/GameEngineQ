//
// Created by abc17 on 2026/8/20.
//

#include "renderer/soft-render/GpuSimulator.h"

#include <cmath>

#include "glm/glm.hpp"
#include "SDL3/SDL_render.h"
#include "SDL3/SDL_surface.h"
#include "SDL3_image/SDL_image.h"
#include "graphics/Shape2DBuilder.h"
#include "transform/transform3d/Transform3DUtil.h"

bool ColorBuffer::savePng(const std::string& path) const {
    if (width <= 0 || height <= 0 || data.size() < static_cast<std::size_t>(width) * height) {
        return false;
    }
    // toSurface 内部已按目标像素格式做 SDL_MapSurfaceRGBA 并处理 pitch，跨平台字节序安全。
    SDL_Surface* surface = toSurface(SDL_PIXELFORMAT_RGBA32);
    if (surface == nullptr) {
        return false;
    }
    const bool ok = IMG_SavePNG(surface, path.c_str());
    SDL_DestroySurface(surface);
    if (!ok) {
        std::cerr << "ColorBuffer::savePng 写文件失败 (" << path << "): " << SDL_GetError() << std::endl;
    }
    return ok;
}

void SoftGPU::BeginRenderPass(RenderPass render_pass) {
    cur_render_pass=render_pass;
    ColorBuffer* target=render_pass.cur_target;
    target->clear({0,0,0,1});
    //重置深度（按当前目标尺寸分配，避免越界和固定 400MB 常驻内存）
    depthBuffer.assign(static_cast<std::size_t>(target->width) * target->height, 1.0f);
}
SoftGPU::~SoftGPU() {
    for (auto& [name, shader] : pipelines_mapping) {
        (void)name;
        delete shader;
    }
    pipelines_mapping.clear();
    for (auto& [name, target] : render_targets_mapping) {
        (void)name;
        delete target;
    }
    render_targets_mapping.clear();
    delete swapchain_texture;
    swapchain_texture = nullptr;
    for (auto* vb : vert_buffers) delete vb;
    for (auto* ib : index_buffers) delete ib;
    for (auto* ub : uniform_buffers) {
        if (ub != nullptr) {
            for (auto* u : ub->uniforms) delete u;
            delete ub;
        }
    }
    vert_buffers.clear();
    index_buffers.clear();
    uniform_buffers.clear();
}

static void runPipeline(const std::vector<std::any>& verts, const std::vector<glm::ivec3> &indices,
                        const Uniform *uniform,ColorBuffer* const target,IShader* shader,bool edgeMode,
                        bool depthTest, std::vector<float>& depthBuffer) {
    //顶点着色
    std::vector<VertexShaderOutput*> vert_outs(verts.size(), nullptr);
    for (size_t i = 0; i < verts.size(); ++i) {
        vert_outs[i] = shader->vertexShader(verts[i],uniform);
    }

    const float W = target->width * 1.0f;
    const float H = target->height * 1.0f;
    const glm::mat4 viewportMatrix = Transform3DUtil::matViewport(W, H);

    for (size_t k = 0; k < indices.size(); ++k) {
        const int idx0 = indices[k][0], idx1 = indices[k][1], idx2 = indices[k][2];
        if (idx0 < 0 || idx1 < 0 || idx2 < 0 ||
            idx0 >= static_cast<int>(vert_outs.size()) ||
            idx1 >= static_cast<int>(vert_outs.size()) ||
            idx2 >= static_cast<int>(vert_outs.size())) {
            continue;
        }
        const auto& vo0 = *vert_outs[idx0];
        const auto& vo1 = *vert_outs[idx1];
        const auto& vo2 = *vert_outs[idx2];
        // 剔除 w 非法或位于相机后方的顶点（防透视除法后的负 w 噪声）
        if (vo0.pos.w == 0.0f || vo1.pos.w == 0.0f || vo2.pos.w == 0.0f) continue;
        glm::vec2 t0 = viewportMatrix * vo0.pos;
        glm::vec2 t1 = viewportMatrix * vo1.pos;
        glm::vec2 t2 = viewportMatrix * vo2.pos;
        PointTriangle2D triangle{t0, t1, t2};
        const float area = triangle.area();
        if (std::abs(area) < 1e-6f) continue; // 退化三角形直接跳过，防重心坐标除 0 产生 NaN

        // 只遍历三角形屏幕包围盒内的像素（与全屏扫描结果完全一致，复杂度降低数个数量级）
        const int minX = std::max(0, static_cast<int>(std::floor(std::min({t0.x, t1.x, t2.x}))));
        const int maxX = std::min(target->width - 1, static_cast<int>(std::ceil(std::max({t0.x, t1.x, t2.x}))));
        const int minY = std::max(0, static_cast<int>(std::floor(std::min({t0.y, t1.y, t2.y}))));
        const int maxY = std::min(target->height - 1, static_cast<int>(std::ceil(std::max({t0.y, t1.y, t2.y}))));

        for (int i = minX; i <= maxX; ++i) {
            for (int j = minY; j <= maxY; ++j) {
                //坐标统统加0.5，才是像素中心
                glm::vec2 screenPos={i+0.5f,j+0.5f};
                if (triangle.contains(screenPos) ){
                    //面积比表示重心坐标
                    PointTriangle2D triangle0{screenPos,t1,t2};
                    PointTriangle2D triangle1{screenPos,t0,t2};
                    PointTriangle2D triangle2{screenPos,t0,t1};
                    float w0=triangle0.area()/area;
                    float w1=triangle1.area()/area;
                    float w2=triangle2.area()/area;

                    const std::size_t depthIndex = static_cast<std::size_t>(j) * target->width + i;
                    if (depthTest) {
                        float deep=w0*vo0.pos.z+w1*vo1.pos.z+w2*vo2.pos.z;
                        if (!(deep < depthBuffer[depthIndex])) continue;
                        depthBuffer[depthIndex] = deep;
                    }

                    if (edgeMode) {
                        // 只画边缘像素，不涂黑内部（避免遮挡已绘制的背景）
                        bool isEdge = (w0 < 0.01f || w1 < 0.01f || w2 < 0.02f);
                        if (isEdge) {
                            target->set(i, j, {0, 1, 1, 1});
                        }
                    }else {
                        FragmentAttrib frag{};
                        frag.viewPos={screenPos,0,1};
                        frag.color=w0*vo0.color+w1*vo1.color+w2*vo2.color;
                        frag.uv=w0*vo0.uv+w1*vo1.uv+w2*vo2.uv;
                        frag.normal=w0*vo0.normal+w1*vo1.normal+w2*vo2.normal;
                        frag.worldPos=w0*vo0.worldPos+w1*vo1.worldPos+w2*vo2.worldPos;
                        frag.viewDepth=w0*vo0.viewDepth+w1*vo1.viewDepth+w2*vo2.viewDepth;
                        target->set(i,j,shader->fragmentShader(&frag,uniform));
                    }
                }
            }
        }
    }

    for (auto* p : vert_outs) delete p; // 释放本批顶点输出，防每帧泄漏
}

void SoftGPU::drawcall(unsigned long long triangle_offset, unsigned long long triangle_count,
    unsigned long long vert_offset,unsigned long long uniform_offset) {
    //每次都从0开始覆盖，每帧都要重新上传
    //顶点索引偏移
    std::vector<glm::ivec3> triangles;
    for (int i=triangle_offset;i<triangle_offset+triangle_count;i++) {
        auto value = index_buffers[cur_render_pass.index_buffer_offset]->indices[i];
        glm::ivec3 triangle={value.x+vert_offset,value.y+vert_offset,value.z+vert_offset};
        triangles.push_back(triangle);
    }
    IShader* shader=cur_render_pass.cur_shader;
    Uniform* uniform=uniform_buffers[cur_render_pass.uniform_buffer_offset]->uniforms[uniform_offset];
    ColorBuffer* target=cur_render_pass.cur_target;
    const std::size_t targetPixels = static_cast<std::size_t>(target->width) * target->height;
    if (depthBuffer.size() != targetPixels) {
        depthBuffer.assign(targetPixels, 1.0f);
    }
    runPipeline(vert_buffers[cur_render_pass.vert_buffer_offset]->vertices,triangles,uniform,target,shader,cur_render_pass.edgeMode,cur_render_pass.depthTest,depthBuffer);
    // triangle_offset+=triangle_count;
}


void SoftGPU::present() {
    if (window == nullptr) return; // 纯离屏模式不刷窗口，结果保留在 swapchain_texture
    // for (int i=0;i<swapchain_texture->width;i++) {
    //     for (int j=0;j<swapchain_texture->height;j++) {
    //         if (swapchain_texture->at(i,j).g>0) {
    //             printf("g");
    //         }
    //     }
    // }
    SDL_Surface* back_surface=swapchain_texture->toSurface();
    auto winsur = SDL_GetWindowSurface(window);
    //据说从显存来的surface要锁定才能正常访问像素数据，其实锁了反而显示不了
    // SDL_LockSurface(winsur);
    SDL_FillSurfaceRect(winsur, nullptr, SDL_MapSurfaceRGB(winsur, 0, 0, 0));
    SDL_BlitSurface(back_surface,NULL,winsur,NULL);
    SDL_UpdateWindowSurface(window);
    // SDL_UnlockSurface(winsur);
    SDL_DestroySurface(back_surface);
    swapchain_texture->clear();

}
