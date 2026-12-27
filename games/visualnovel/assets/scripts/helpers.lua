-- 纯数据构造函数库：所有函数只在加载期返回普通 Lua 表，不返回闭包，也不修改任何游戏状态。
-- C++ 剧本加载器（VnScriptLoader）把这些命令表一次性解析成 C++ 命令结构体。

local C = {}

C.LAYER = {
    background = 1,
    character = 2,
    foreground = 3,
    ui = 4,
}

function C.rgba(r, g, b, a)
    return { r = r, g = g, b = b, a = a or 1 }
end

function C.rect(x, y, w, h)
    return { x = x, y = y, w = w, h = h }
end

function C.fullRect()
    return C.rect(0, 0, 1920, 1080)
end

-- transform: { dstrect={x,y,w,h}, srcrect=可选, r=角度, center={x,y}, flip=bool }
function C.transform(t)
    t = t or {}
    local o = {
        dstrect = t.dstrect or C.fullRect(),
        r = t.r or 0,
        center = t.center or { x = 0, y = 0 },
        flip = t.flip or false,
    }
    if t.srcrect ~= nil then
        o.srcrect = t.srcrect
    end
    return o
end

function C.drawInfo(t)
    return {
        id = t.id,
        layer = t.layer or C.LAYER.background,
        order = t.order or 0,
        textureId = t.textureId or "white",
        transform = C.transform(t.transform),
        color = t.color or C.rgba(1, 1, 1, 1),
        enabled = t.enabled ~= false,
    }
end

-- ========== 资源声明 ==========
function C.preloadImage(id, path) return { cmd = "preload_image", id = id, path = path } end
function C.preloadFont(id, path, fontSize) return { cmd = "preload_font", id = id, path = path, fontSize = fontSize } end
function C.preloadText(id, fontId, text, wrapWidth)
    return { cmd = "preload_text", id = id, fontId = fontId, text = text, wrapWidth = wrapWidth or 0 }
end
function C.unload(id, resourceType) return { cmd = "unload", id = id, resourceType = resourceType or "texture" } end

-- ========== 场景显示控制 ==========
function C.show(info) return { cmd = "show", drawInfo = C.drawInfo(info) } end

-- 便捷精灵构造：x,y 为逻辑坐标左上角，w,h 为显示宽高
function C.sprite(id, textureId, x, y, w, h, layerId, order, color, extraTransform)
    local t = extraTransform or {}
    t.dstrect = C.rect(x, y, w, h)
    return C.show({
        id = id, textureId = textureId, layer = layerId or C.LAYER.foreground,
        order = order or 0, color = color, transform = t,
    })
end

function C.rectBox(id, x, y, w, h, color, layerId, order)
    return C.sprite(id, "white", x, y, w, h, layerId or C.LAYER.background, order or 0, color)
end

function C.remove(id) return { cmd = "remove", id = id } end
function C.setColor(id, color) return { cmd = "set_color", id = id, color = color } end
function C.setTransform(id, t) return { cmd = "set_transform", id = id, transform = C.transform(t) } end
function C.clearScene(clearHistory) return { cmd = "clear_scene", clearHistory = clearHistory or false } end

-- ========== 动画预设 ==========
function C.anim(target, effect, opts)
    opts = opts or {}
    local o = { cmd = "anim", target = target, effect = effect }
    if opts.from ~= nil then o.from = opts.from end
    if opts.to ~= nil then o.to = opts.to end
    if opts.duration ~= nil then o.duration = opts.duration end
    if opts.intensity ~= nil then o.intensity = opts.intensity end
    if opts.amplitude ~= nil then o.amplitude = opts.amplitude end
    if opts.frequency ~= nil then o.frequency = opts.frequency end
    return o
end

function C.fadeIn(target, duration, from, to)
    return C.anim(target, "fadeIn", { duration = duration, from = from, to = to })
end
function C.fadeOut(target, duration, from, to)
    return C.anim(target, "fadeOut", { duration = duration, from = from, to = to })
end
function C.slideX(target, from, to, duration) return C.anim(target, "slideX", { from = from, to = to, duration = duration }) end
function C.slideY(target, from, to, duration) return C.anim(target, "slideY", { from = from, to = to, duration = duration }) end
function C.shake(target, duration, intensity, frequency)
    return C.anim(target, "shake", { duration = duration, intensity = intensity, frequency = frequency })
end
function C.float(target, duration, amplitude) return C.anim(target, "float", { duration = duration, amplitude = amplitude }) end
function C.rotate(target, duration, from, to)
    return C.anim(target, "rotate", { duration = duration, from = from, to = to })
end

-- ========== 对话 / 流程控制 ==========
function C.say(charName, word) return { cmd = "say", char = charName or "", word = word or "" } end
function C.nvl(text, opts)
    opts = opts or {}
    return {
        cmd = "nvl", text = text,
        wrapWidth = opts.wrapWidth or 1600,
        yOffset = opts.yOffset or 120,
        color = opts.textColor or C.rgba(1, 1, 1, 1),
        bgColor = opts.bgColor or C.rgba(0, 0, 0, 0.5),
    }
end

-- options: { {text="...", nextScript="..."}, ... }
function C.menu(options)
    local opts = {}
    for i, opt in ipairs(options) do
        opts[i] = { text = opt.text, nextScript = opt.nextScript or opt.next or "" }
    end
    return { cmd = "menu", options = opts }
end

function C.pause() return { cmd = "pause" } end
function C.wait(seconds) return { cmd = "wait", seconds = seconds } end
function C.jump(scriptName) return { cmd = "jump", target = scriptName } end
function C.screen(screenName) return { cmd = "screen", target = screenName } end

return C
