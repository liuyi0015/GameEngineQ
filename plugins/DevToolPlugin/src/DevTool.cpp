#include "DevTool.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>

#include <SDL3/SDL.h>
#include <SDL3/SDL_surface.h>
#include <SDL3_image/SDL_image.h>

#include <glm/glm.hpp>

#include "core/Json.h"
#include "ecs/BaseComponents.h"
#include "ecs/Util.h"
#include "ecs/comps/TextComponents.h"
#include "ecs/util/Entity2DUtil.h"
#include "ecs/util/TransformSceneUtil.h"
#include "input/InputState.h"
#include "platform/WindowCapture.h"

namespace devtool {

namespace {

    double round2(double v) {
        return std::round(v * 100.0) / 100.0;
    }

    double round3(double v) {
        return std::round(v * 1000.0) / 1000.0;
    }

    std::string formatF(double v, int prec) {
        std::ostringstream os;
        os.setf(std::ios::fixed);
        os.precision(prec);
        os << v;
        return os.str();
    }

    std::string localTimeString() {
        const std::time_t now = std::time(nullptr);
        std::tm tmv{};
#ifdef _WIN32
        localtime_s(&tmv, &now);
#else
        localtime_r(&now, &tmv);
#endif
        char buf[32];
        std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tmv);
        return std::string(buf);
    }

    gamejson::Value vec3Json(glm::vec3 v) {
        gamejson::Value arr = gamejson::Value::ofArray();
        arr.push(gamejson::Value::ofNum(round3(static_cast<double>(v.x))));
        arr.push(gamejson::Value::ofNum(round3(static_cast<double>(v.y))));
        arr.push(gamejson::Value::ofNum(round3(static_cast<double>(v.z))));
        return arr;
    }

    std::string compactJsonLine(const gamejson::Value& v) {
        std::string s = v.dump(0);
        s.erase(std::remove(s.begin(), s.end(), '\r'), s.end());
        s.erase(std::remove(s.begin(), s.end(), '\n'), s.end());
        return s;
    }

    // 安全删去末尾一个完整 UTF-8 码点（汉字 3 字节不会被从中间切断）
    void eraseLastCodepoint(std::string& s) {
        if (s.empty()) return;
        // 找到最后一个 UTF-8 首字节的位置
        size_t pos = s.size() - 1;
        while (pos > 0 && (static_cast<unsigned char>(s[pos]) & 0xC0u) == 0x80u) --pos;
        s.erase(pos);
    }

    void setEntityEnabled(ecs::Scene* scene, Entity e, bool on) {
        if (scene && e != 0 && ecs::isEntityAlive(scene, e)) {
            ecs::setComponent<ecs::Enabled>(scene, e, ecs::Enabled{on});
        }
    }

} // namespace

std::vector<NearbyEntityInfo> collectNearbyNamedEntities(
        ecs::Scene* scene, glm::vec3 origin, float radius, int maxCount,
        const std::vector<std::string>& excludePrefixes) {
    std::vector<NearbyEntityInfo> out;
    if (scene == nullptr || radius <= 0.0f || maxCount <= 0) return out;

    for (Entity e : ecs::getEntities<Transform3DComp>(scene)) {
        if (!ecs::isEntityAlive(scene, e)) continue;
        const auto* nm = ecs::getComponentPtr<ecs::Name>(scene, e);
        if (nm == nullptr || nm->value.empty()) continue;
        bool excluded = false;
        for (const auto& pfx : excludePrefixes) {
            if (!pfx.empty() && nm->value.rfind(pfx, 0) == 0) { excluded = true; break; }
        }
        if (excluded) continue;
        const auto* tc = ecs::getComponentPtr<Transform3DComp>(scene, e);
        if (tc == nullptr) continue;
        const Transform3D wt = TransformSceneUtil::computeLocalToWorldTransform(*tc, scene);
        const float d = glm::length(wt.position - origin);
        if (d <= radius) out.push_back(NearbyEntityInfo{e, nm->value, d, wt.position});
    }
    std::sort(out.begin(), out.end(), [](const NearbyEntityInfo& a, const NearbyEntityInfo& b) {
        if (std::fabs(a.distance - b.distance) > 1e-4f) return a.distance < b.distance;
        return a.entity < b.entity;
    });
    if (static_cast<int>(out.size()) > maxCount) out.resize(static_cast<size_t>(maxCount));
    return out;
}

DevTool::~DevTool() {
    closeOverlay();
    if (overlayScene_ != nullptr) {
        for (Entity e : overlayEntities_) {
            if (e != 0 && ecs::isEntityAlive(overlayScene_, e)) ecs::destroyEntity(overlayScene_, e);
        }
        overlayEntities_.clear();
    }
}

void DevTool::notify(const std::string& text) {
    if (noticeHandler_) noticeHandler_(text);
    std::printf("[DevTool] %s\n", text.c_str());
    std::fflush(stdout);
}

void DevTool::ensureSeqInitialized() {
    if (lastSeq_ >= 0) return;
    lastSeq_ = 0;
    const std::filesystem::path txtPath = std::filesystem::path(config_.outputDir) / "feedback.txt";
    std::ifstream in(txtPath, std::ios::binary);
    std::string line;
    while (std::getline(in, line)) {
        line.erase(std::remove(line.begin(), line.end(), '\r'), line.end());
        if (!line.empty()) ++lastSeq_;
    }
}

void DevTool::update(SDL_Window* window, ecs::Scene* scene) {
    const bool wasCapturing = capturingRemark_;
    if (!capturingRemark_) {
        if (config_.hotReloadKey != SDL_SCANCODE_UNKNOWN && InputState::isPressed(config_.hotReloadKey)) {
            triggerHotReload();
        }
        if (config_.feedbackKey != SDL_SCANCODE_UNKNOWN && InputState::isPressed(config_.feedbackKey)) {
            startFeedbackCapture(window, scene);
        }
    }

    // 打字期间或刚结束本帧都拦截游戏快捷键（刚结束那帧 InputState 里仍有 Esc/Enter 的 isPressed）
    blocksInputThisFrame_ = capturingRemark_ || justClosed_ || wasCapturing;
    justClosed_ = false;

    if (capturingRemark_) {
        refreshOverlayText();
    }
}

bool DevTool::handleEvent(const SDL_Event& event) {
    if (!capturingRemark_) return false;

    switch (event.type) {
        case SDL_EVENT_TEXT_INPUT: {
            if (event.text.text != nullptr) {
                pendingRemark_ += event.text.text;
                const size_t limit = static_cast<size_t>(std::max(8, config_.maxRemarkBytes));
                if (pendingRemark_.size() > limit) {
                    pendingRemark_.resize(limit);
                    while (!pendingRemark_.empty() &&
                           (static_cast<unsigned char>(pendingRemark_.back()) & 0xC0u) == 0x80u) {
                        pendingRemark_.pop_back();
                    }
                }
            }
            composition_.clear();
            refreshOverlayText(true);
            return true;
        }
        case SDL_EVENT_TEXT_EDITING:
            composition_ = (event.edit.text != nullptr) ? event.edit.text : "";
            refreshOverlayText(true);
            return true;
        case SDL_EVENT_KEY_DOWN: {
            const SDL_Scancode sc = event.key.scancode;
            if (sc == SDL_SCANCODE_BACKSPACE) {
                if (composition_.empty()) eraseLastCodepoint(pendingRemark_);
                refreshOverlayText(true);
                return true; // 支持按住连续退格
            }
            if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) {
                if (!event.key.repeat) {
                    std::string summary;
                    finishFeedbackCapture(pendingRemark_, summary);
                }
                return true;
            }
            if (sc == SDL_SCANCODE_ESCAPE) {
                if (!event.key.repeat) {
                    // Esc = 这条不写备注直接保存（不丢点），并吞掉事件防游戏退出
                    std::string summary;
                    finishFeedbackCapture("", summary);
                }
                return true;
            }
            // 其它所有按键在打字期间都吞掉，不让宿主快捷键/交互触发
            return true;
        }
        case SDL_EVENT_MOUSE_MOTION:
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_WHEEL:
            return true; // 打字时鼠标视角不转、点击不锁鼠标
        default:
            return false;
    }
}

void DevTool::startFeedbackCapture(SDL_Window* window, ecs::Scene* scene) {
    if (!config_.promptRemarkOnF8) {
        std::string summary, img;
        triggerFeedback(window, scene, summary, img);
        return;
    }
    if (capturingRemark_) return; // 已开着输入条时忽略重复 F8

    pending_ = prepareSnapshot(window, scene);
    pendingRemark_.clear();
    composition_.clear();
    lastShownBodyText_.clear();

    if (scene != nullptr) {
        ensureOverlayEntities(scene);
        refreshOverlayText(true);
    }
    capturingRemark_ = true;
    if (window != nullptr) {
        SDL_StartTextInput(window); // 开启 IME 并产出 SDL_EVENT_TEXT_INPUT（SDL3 默认不开启文本事件）
        textInputWindow_ = window;
    }
    notify(pending_.tag + " 已截屏，输入备注后按 Enter（或直接按 Esc 保存本条）");
}

bool DevTool::finishFeedbackCapture(const std::string& remark, std::string& summaryOut) {
    if (!pending_.active) return false;
    const PendingSnapshot snap = pending_;
    const bool ok = writeSnapshot(snap, remark, summaryOut);
    pending_.active = false;
    closeOverlay();
    capturingRemark_ = false;
    justClosed_ = true; // 让紧接着的 update 把本次 Enter/Esc 的 InputState::isPressed 屏蔽掉
    return ok;
}

bool DevTool::triggerFeedback(SDL_Window* window, ecs::Scene* scene, std::string& summaryOut, std::string& imagePathOut) {
    try {
        const PendingSnapshot snap = prepareSnapshot(window, scene);
        imagePathOut = snap.imagePath;
        return writeSnapshot(snap, "", summaryOut);
    } catch (const std::exception& e) {
        summaryOut = std::string("F8 反馈写入失败：") + e.what();
        notify(summaryOut);
        return false;
    }
}

DevTool::PendingSnapshot DevTool::prepareSnapshot(SDL_Window* window, ecs::Scene* scene) {
    PendingSnapshot snap;
    const std::filesystem::path outDir = std::filesystem::absolute(std::filesystem::path(config_.outputDir));
    std::error_code ec;
    std::filesystem::create_directories(outDir, ec);
    ensureSeqInitialized();

    const int seq = ++lastSeq_;
    char seqBuf[16];
    std::snprintf(seqBuf, sizeof(seqBuf), "%04d", seq);
    snap.seq = seq;
    snap.seqBuf = seqBuf;
    snap.tag = std::string("#") + seqBuf;
    snap.timeStr = localTimeString();

    if (config_.captureScreenshot && window != nullptr) {
        int w = 0, h = 0;
        std::vector<uint8_t> rgba;
        std::string capErr;
        if (platform::captureWindowRgba(window, w, h, rgba, capErr)) {
            SDL_Surface* surf = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_RGBA32, rgba.data(), w * 4);
            if (surf != nullptr) {
                const auto pngPath = outDir / ("feedback_" + snap.seqBuf + ".png");
                if (IMG_SavePNG(surf, pngPath.string().c_str())) {
                    snap.imagePath = pngPath.string();
                } else {
                    const auto bmpPath = outDir / ("feedback_" + snap.seqBuf + ".bmp");
                    if (SDL_SaveBMP(surf, bmpPath.string().c_str())) {
                        snap.imagePath = bmpPath.string();
                        snap.shotNote = "PNG 保存失败已回退 BMP";
                    } else {
                        snap.shotNote = std::string("图片保存失败：") + SDL_GetError();
                    }
                }
                SDL_DestroySurface(surf);
            } else {
                snap.shotNote = std::string("创建截图 SDL_Surface 失败：") + SDL_GetError();
            }
        } else {
            snap.shotNote = capErr;
        }
    } else {
        snap.shotNote = (config_.captureScreenshot ? "无窗口句柄，仅写文本反馈" : "配置关闭了截图，仅写文本反馈");
    }

    snap.ctx = contextProvider_ ? contextProvider_() : FeedbackContext{};
    snap.nearby = collectNearbyNamedEntities(
            scene, snap.ctx.position, config_.nearbyRadius, config_.nearbyMaxCount, config_.excludeNamePrefixes);
    snap.active = true;
    return snap;
}

bool DevTool::writeSnapshot(const PendingSnapshot& snap, const std::string& remark, std::string& summaryOut) {
    try {
        const std::filesystem::path outDir = std::filesystem::absolute(std::filesystem::path(config_.outputDir));
        gamejson::Value rec = gamejson::Value::ofObject();
        rec.set("seq", gamejson::Value::ofInt(snap.seq));
        rec.set("tag", gamejson::Value::ofStr(snap.tag));
        rec.set("time", gamejson::Value::ofStr(snap.timeStr));
        rec.set("remark", gamejson::Value::ofStr(remark));
        rec.set("image", gamejson::Value::ofStr(snap.imagePath));
        rec.set("area", gamejson::Value::ofStr(snap.ctx.areaTitle));
        rec.set("hint", gamejson::Value::ofStr(snap.ctx.interactHint));
        rec.set("note", gamejson::Value::ofStr(snap.ctx.note));
        rec.set("yawDeg", gamejson::Value::ofNum(round2(snap.ctx.yawDeg)));
        rec.set("pitchDeg", gamejson::Value::ofNum(round2(snap.ctx.pitchDeg)));
        rec.set("pos", vec3Json(snap.ctx.position));
        if (!snap.shotNote.empty()) rec.set("screenshotNote", gamejson::Value::ofStr(snap.shotNote));

        gamejson::Value nbArr = gamejson::Value::ofArray();
        for (const auto& nb : snap.nearby) {
            gamejson::Value o = gamejson::Value::ofObject();
            o.set("entity", gamejson::Value::ofInt(static_cast<long long>(nb.entity)));
            o.set("name", gamejson::Value::ofStr(nb.name));
            o.set("dist", gamejson::Value::ofNum(round2(nb.distance)));
            o.set("pos", vec3Json(nb.worldPos));
            nbArr.push(std::move(o));
        }
        rec.set("nearby", std::move(nbArr));

        const auto jsonlPath = outDir / "feedback.jsonl";
        {
            std::ofstream jout(jsonlPath, std::ios::app | std::ios::binary);
            if (!jout) throw std::runtime_error("无法写入 feedback.jsonl: " + jsonlPath.string());
            jout << compactJsonLine(rec) << '\n';
        }

        std::string nbText;
        for (size_t i = 0; i < snap.nearby.size(); ++i) {
            if (i != 0) nbText += ", ";
            nbText += snap.nearby[i].name + "(" + formatF(snap.nearby[i].distance, 2) + "m)";
        }
        std::ostringstream human;
        human << snap.tag << " | remark=" << (remark.empty() ? std::string("(无)") : remark)
              << " | " << snap.timeStr
              << " | pos=(" << formatF(snap.ctx.position.x, 2) << "," << formatF(snap.ctx.position.y, 2) << "," << formatF(snap.ctx.position.z, 2) << ")"
              << " yaw=" << formatF(snap.ctx.yawDeg, 1)
              << " | area=" << snap.ctx.areaTitle
              << " | hint=" << snap.ctx.interactHint
              << (snap.ctx.note.empty() ? "" : (" | note=" + snap.ctx.note))
              << " | nearby: " << (nbText.empty() ? std::string("无") : nbText)
              << (snap.imagePath.empty() ? (" | 未截图(" + snap.shotNote + ")") : (" | image=" + snap.imagePath));

        const auto txtPath = outDir / "feedback.txt";
        {
            std::ofstream tout(txtPath, std::ios::app | std::ios::binary);
            if (!tout) throw std::runtime_error("无法写入 feedback.txt: " + txtPath.string());
            tout << human.str() << '\n';
        }

        const std::string nearShort = snap.nearby.empty() ? std::string("附近无实例") : snap.nearby[0].name;
        summaryOut = snap.tag + " 已保存反馈" + (remark.empty() ? std::string("") : ("（含备注）")) + " | 最近: " + nearShort;
        notify(summaryOut);
        std::printf("[DevTool] 反馈日志: %s\n", txtPath.string().c_str());
        std::fflush(stdout);
        return true;
    } catch (const std::exception& e) {
        summaryOut = std::string("反馈写入失败：") + e.what();
        notify(summaryOut);
        return false;
    }
}

glm::vec2 DevTool::hudToWorld(float px, float py) const {
    return {px - config_.hudPixelSize.x * 0.5f + config_.hudWorldCenter.x,
            config_.hudPixelSize.y * 0.5f - py + config_.hudWorldCenter.y};
}

void DevTool::ensureOverlayEntities(ecs::Scene* scene) {
    if (overlayScene_ != scene && overlayScene_ != nullptr) {
        for (Entity e : overlayEntities_) {
            if (e != 0 && ecs::isEntityAlive(overlayScene_, e)) ecs::destroyEntity(overlayScene_, e);
        }
        overlayEntities_.clear();
    }
    overlayScene_ = scene;
    if (overlayEntities_.size() == 3 &&
        ecs::isEntityAlive(scene, overlayEntities_[0]) &&
        ecs::isEntityAlive(scene, overlayEntities_[1]) &&
        ecs::isEntityAlive(scene, overlayEntities_[2])) {
        for (Entity e : overlayEntities_) setEntityEnabled(scene, e, true);
        return;
    }
    overlayEntities_.clear();

    // 背景条（HUD 像素中心 (640, 480)，宽 920 高 84 -> y 438..522，避开 y536 的 toast 与 y592 的交互提示）
    const glm::vec2 barCenter = hudToWorld(640.0f, 480.0f);
    const float barW = 920.0f, barH = 84.0f;
    Entity bg = ecs2d::createColorRect2D(scene, barCenter.x - barW * 0.5f, barCenter.y - barH * 0.5f,
                                         barW, barH, {0.05f, 0.09f, 0.13f, 0.94f}, 85, true);

    Entity hintE = ecs::createEntity(scene);
    ecs::setComponent<ecs::Enabled>(scene, hintE, ecs::Enabled{true});
    ecs::setComponent<Transform2DComp>(scene, hintE,
        Transform2DComp{Transform2D{hudToWorld(640.0f, 456.0f), 0.0f, glm::vec2(1.0f, 1.0f)}, nullptr});
    TextLabelComp hintLbl{};
    hintLbl.text = "输入备注（可用中文输入法）   [Enter] 保存   [Esc] 不写备注直接存本条";
    hintLbl.fontPath = config_.fontPath;
    hintLbl.fontSize = 15;
    hintLbl.color = SDL_Color{140, 235, 205, 255};
    hintLbl.z_order = 86;
    ecs::setComponent<TextLabelComp>(scene, hintE, hintLbl);

    Entity bodyE = ecs::createEntity(scene);
    ecs::setComponent<ecs::Enabled>(scene, bodyE, ecs::Enabled{true});
    ecs::setComponent<Transform2DComp>(scene, bodyE,
        Transform2DComp{Transform2D{hudToWorld(640.0f, 496.0f), 0.0f, glm::vec2(1.0f, 1.0f)}, nullptr});
    TextLabelComp bodyLbl{};
    bodyLbl.text = "备注: ";
    bodyLbl.fontPath = config_.fontPath;
    bodyLbl.fontSize = 21;
    bodyLbl.color = SDL_Color{255, 244, 196, 255};
    bodyLbl.z_order = 87;
    ecs::setComponent<TextLabelComp>(scene, bodyE, bodyLbl);

    overlayEntities_ = {bg, hintE, bodyE};
}

void DevTool::refreshOverlayText(bool force) {
    if (overlayScene_ == nullptr || overlayEntities_.size() != 3) return;
    const bool cursorOn = ((SDL_GetTicks() / 450u) % 2u) == 0u;
    std::string body = "备注: " + pendingRemark_;
    if (!composition_.empty()) body += " (" + composition_ + ")";
    body += cursorOn ? "|" : " ";
    if (force || body != lastShownBodyText_) {
        if (auto* lbl = ecs::getComponentPtr<TextLabelComp>(overlayScene_, overlayEntities_[2])) {
            lbl->text = body;
        }
        lastShownBodyText_ = body;
    }
}

void DevTool::closeOverlay() {
    if (textInputWindow_ != nullptr) {
        SDL_StopTextInput(textInputWindow_);
        textInputWindow_ = nullptr;
    }
    if (overlayScene_ != nullptr) {
        for (Entity e : overlayEntities_) setEntityEnabled(overlayScene_, e, false);
    }
    pendingRemark_.clear();
    composition_.clear();
}

bool DevTool::triggerHotReload() {
    if (!hotReloadHandler_) {
        notify("未注册热重载回调，F5 未生效");
        return false;
    }
    try {
        std::string msg;
        const bool ok = hotReloadHandler_(msg);
        if (ok) notify(msg.empty() ? "F5 热重载完成" : msg);
        else notify("F5 重载未应用（保留原场景）：" + (msg.empty() ? "数据校验未通过" : msg));
        return ok;
    } catch (const std::exception& e) {
        notify(std::string("F5 重载异常（已保留原场景）：") + e.what());
        return false;
    } catch (...) {
        notify("F5 重载发生未知异常（已保留原场景）");
        return false;
    }
}

} // namespace devtool
