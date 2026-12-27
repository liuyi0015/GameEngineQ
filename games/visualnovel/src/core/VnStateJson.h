#ifndef GAMEENGINEQ_VN_STATE_JSON_H
#define GAMEENGINEQ_VN_STATE_JSON_H

#include <string>
#include <vector>

#include "Json.h"
#include "VnTypes.h"

namespace vn {

    vnjson::Value colorToJson(const Color4& c);
    Color4 colorFromJson(const vnjson::Value& v, const Color4& def = {});
    vnjson::Value rectToJson(const RectF& r);
    RectF rectFromJson(const vnjson::Value& v, const RectF& def = {});
    vnjson::Value transformToJson(const TransformData& t);
    TransformData transformFromJson(const vnjson::Value& v);
    vnjson::Value drawInfoToJson(const DrawInfoData& d);
    DrawInfoData drawInfoFromJson(const vnjson::Value& v);
    vnjson::Value dialogueToJson(const DialogueData& d);
    DialogueData dialogueFromJson(const vnjson::Value& v);
    vnjson::Value stateToJson(const VnState& s);
    VnState stateFromJson(const vnjson::Value& v);

    // 存档文件封装（state + 最近若干条历史快照，避免超大历史导致 JSON 文件失控）：
    // 单文件读写由 VnRuntime 完成，这里只负责 JSON 结构转换。
    vnjson::Value saveFileToJson(const VnState& currentState, const std::vector<VnState>& history);
    bool saveFileFromJson(const vnjson::Value& root, VnState& outState, std::vector<VnState>& outHistory, std::string* error = nullptr);

} // namespace vn

#endif // GAMEENGINEQ_VN_STATE_JSON_H
