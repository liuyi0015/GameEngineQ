-- 测试剧本：改编自 OpenVisualNovel vn/scripts/test_scripts.lua
local C = require("helpers")
local L = C.LAYER

local scripts = {}

scripts.script1 = {
    C.clearScene(false),
    C.preloadImage("game_bg", "assets/images/bg/game_bg.jpg"),
    C.preloadImage("1", "assets/images/char/1.png"),
    C.sprite("game_bg", "game_bg", 0, 0, 1920, 1080, L.background, 1),
    C.say("Alice", "Hello, open visual novel framework!"),
    C.pause(),
    C.sprite("1", "1", 0, 0, 1920, 1080, L.background, 3),
    C.slideY("1", 0, 0, 1.0),
    C.wait(1.0),
    C.fadeOut("1"),
    C.pause(),
    C.preloadText("t1", "f1", "Welcome to the game!", 1500),
    C.show({
        id = "t1", layer = L.foreground, order = 1, textureId = "t1",
        transform = { dstrect = C.rect(500, 800, 800, 70), r = -5 },
        color = C.rgba(0, 1, 0, 1),
    }),
    C.pause(),
    C.remove("t1"),
    C.remove("game_bg"),
    C.fadeIn("1", 1.5, 0, 1),
    C.pause(),
    C.say("Alice", "Hello, Bob!"),
    C.pause(),
    (function()
        local s = "Hello, Alice!超长文本测试，尝试单句超过历史记录显示范围会怎么样"
        for _ = 1, 9 do s = s .. "Hello, Alice!超长文本测试" end
        return C.say("Bob", s)
    end)(),
    C.pause(),
    C.jump("script2"),
}

scripts.script2 = {
    C.say("Alice", "This is the second script."),
    C.pause(),
    C.say("Bob", "Timer!"),
    C.wait(2),
    C.say("Bob", "2 seconds passed."),
    C.pause(),
    C.setTransform("1", { r = -10, dstrect = C.rect(0, 0, 1920, 1080) }),
    C.say("Alice", "其实是可以说中文的，换行也行。换行测试其实是可以说中文的，换行也行。换行测试其实是可以说中文的，换行也行。换行测试"),
    C.pause(),
    C.menu({
        { text = "直接测试（10000 条压力测试）", nextScript = "fortest" },
        { text = "测试什么？", nextScript = "script3" },
    }),
}

scripts.script3 = {
    C.say("Bob", "是存档压力测试和循环脚本测试"),
    C.pause(),
    C.jump("fortest"),
}

scripts.fortest = {}
for i = 1, 10000 do
    local text = "先预计算各对话偏移，然后根据视口的偏移渲染图片，这样感觉简单，而且偏移达到像素级" .. i
    for _ = 1, 2 do text = text .. text end
    table.insert(scripts.fortest, C.say("Alice", text))
    table.insert(scripts.fortest, C.pause())
end

return scripts
