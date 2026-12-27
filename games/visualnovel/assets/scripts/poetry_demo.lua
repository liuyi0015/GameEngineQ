-- 古典诗词意境展示：改编自 OpenVisualNovel vn/scripts/poetry_demo.lua
local C = require("helpers")
local L = C.LAYER

local scripts = {}

scripts.intro = {
    C.clearScene(false),
    C.preloadImage("ink_bg", "assets/images/bg/ink_bg.jpg"),
    C.preloadImage("moon", "assets/images/poetry/moon.png"),
    C.preloadImage("mountain", "assets/images/poetry/mountain.png"),
    C.preloadImage("boat", "assets/images/poetry/boat.png"),
    C.preloadImage("flower", "assets/images/poetry/flower.png"),
    C.preloadImage("tower", "assets/images/poetry/tower.png"),
    C.sprite("ink_bg", "ink_bg", 0, 0, 1920, 1080, L.background, 0, C.rgba(1, 1, 1, 0)),
    C.fadeIn("ink_bg", 2.0, 0, 1),
    C.nvl("古典诗词意境展示系统", { bgColor = C.rgba(0.05, 0.08, 0.12, 0.55) }),
    C.wait(2.0),
    C.nvl("本系统通过可视化手段，呈现经典诗词的意境之美"),
    C.pause(),
    C.nvl("请选择要欣赏的诗词场景..."),
    C.pause(),
    C.menu({
        { text = "静夜思 - 月夜思乡", nextScript = "jingyesi" },
        { text = "江雪 - 寒江独钓", nextScript = "jiangxue" },
        { text = "春晓 - 春日清晨", nextScript = "chunxiao" },
        { text = "登鹳雀楼 - 登高望远", nextScript = "guanquelou" },
    }),
}

scripts.jingyesi = {
    C.nvl("《静夜思》- 李白"),
    C.pause(),
    C.sprite("night_sky", "ink_bg", 0, 0, 1920, 1080, L.background, 1, C.rgba(0.1, 0.1, 0.3, 0)),
    C.fadeIn("night_sky", 2.0, 0, 1),
    C.nvl("床前明月光"),
    C.wait(2.0),
    C.sprite("moon", "moon", 800, 200, 200, 200, L.foreground, 2, C.rgba(1, 1, 0.8, 0)),
    C.slideY("moon", 1200, 200, 3.0),
    C.fadeIn("moon", 3.0, 0, 1),
    C.nvl("疑是地上霜"),
    C.wait(3.0),
    C.nvl("举头望明月"),
    C.pause(),
    C.float("moon", 4.0, 15),
    C.nvl("低头思故乡"),
    C.pause(),
    C.nvl("【场景展示完毕】月光如水，思念悠远..."),
    C.pause(),
    C.remove("night_sky"),
    C.remove("moon"),
    C.menu({
        { text = "返回主菜单", nextScript = "poetry_back_to_menu" },
        { text = "下一个场景", nextScript = "jiangxue" },
    }),
}

scripts.jiangxue = {
    C.nvl("《江雪》- 柳宗元"),
    C.pause(),
    C.sprite("snow_bg", "ink_bg", 0, 0, 1920, 1080, L.background, 1, C.rgba(0.9, 0.9, 0.95, 0)),
    C.fadeIn("snow_bg", 2.0, 0, 1),
    C.nvl("千山鸟飞绝"),
    C.wait(2.0),
    C.sprite("mountain", "mountain", 200, 300, 600, 400, L.foreground, 2, C.rgba(0.3, 0.3, 0.4, 0)),
    C.slideX("mountain", -600, 200, 2.5),
    C.fadeIn("mountain", 2.5, 0, 0.6),
    C.nvl("万径人踪灭"),
    C.wait(2.5),
    C.sprite("boat", "boat", 1000, 600, 300, 150, L.foreground, 3, C.rgba(0.2, 0.2, 0.2, 0)),
    C.slideX("boat", 1920, 1000, 3.0),
    C.fadeIn("boat", 3.0, 0, 1),
    C.nvl("孤舟蓑笠翁"),
    C.wait(3.0),
    C.float("boat", 3.0, 10),
    C.nvl("独钓寒江雪"),
    C.pause(),
    C.nvl("【场景展示完毕】天地之间，唯余一舟一人..."),
    C.pause(),
    C.remove("snow_bg"),
    C.remove("mountain"),
    C.remove("boat"),
    C.menu({
        { text = "返回主菜单", nextScript = "poetry_back_to_menu" },
        { text = "下一个场景", nextScript = "chunxiao" },
    }),
}

scripts.chunxiao = {
    C.nvl("《春晓》- 孟浩然"),
    C.pause(),
    C.sprite("spring_bg", "ink_bg", 0, 0, 1920, 1080, L.background, 1, C.rgba(1, 0.9, 0.95, 0)),
    C.fadeIn("spring_bg", 2.0, 0, 1),
    C.nvl("春眠不觉晓"),
    C.wait(2.0),
    C.sprite("flower1", "flower", 400, -100, 80, 80, L.foreground, 2, C.rgba(1, 0.7, 0.8, 0)),
    C.fadeIn("flower1", 1.0, 0, 1),
    C.slideY("flower1", -100, 500, 4.0),
    C.nvl("处处闻啼鸟"),
    C.wait(2.0),
    C.sprite("flower2", "flower", 800, -100, 80, 80, L.foreground, 3, C.rgba(1, 0.8, 0.9, 0)),
    C.fadeIn("flower2", 1.0, 0, 1),
    C.slideY("flower2", -100, 600, 5.0),
    C.nvl("夜来风雨声"),
    C.wait(2.0),
    C.sprite("flower3", "flower", 1200, -100, 80, 80, L.foreground, 4, C.rgba(1, 0.75, 0.85, 0)),
    C.fadeIn("flower3", 1.0, 0, 1),
    C.slideY("flower3", -100, 550, 4.5),
    C.nvl("花落知多少"),
    C.pause(),
    C.nvl("【场景展示完毕】春花烂漫，生机盎然..."),
    C.pause(),
    C.remove("spring_bg"),
    C.remove("flower1"),
    C.remove("flower2"),
    C.remove("flower3"),
    C.menu({
        { text = "返回主菜单", nextScript = "poetry_back_to_menu" },
        { text = "下一个场景", nextScript = "guanquelou" },
    }),
}

scripts.guanquelou = {
    C.nvl("《登鹳雀楼》- 王之涣"),
    C.pause(),
    C.sprite("sunset_bg", "ink_bg", 0, 0, 1920, 1080, L.background, 1, C.rgba(1, 0.8, 0.5, 0)),
    C.fadeIn("sunset_bg", 2.0, 0, 1),
    C.nvl("白日依山尽"),
    C.wait(2.0),
    C.sprite("tower", "tower", 700, 300, 500, 600, L.foreground, 2, C.rgba(1, 1, 1, 0)),
    C.slideY("tower", 1200, 300, 3.0),
    C.fadeIn("tower", 3.0, 0, 1),
    C.nvl("黄河入海流"),
    C.wait(3.0),
    C.float("tower", 5.0, 20),
    C.nvl("欲穷千里目"),
    C.pause(),
    C.nvl("更上一层楼"),
    C.pause(),
    C.nvl("【场景展示完毕】登高望远，胸怀壮阔..."),
    C.pause(),
    C.remove("sunset_bg"),
    C.remove("tower"),
    C.menu({
        { text = "返回主菜单", nextScript = "poetry_back_to_menu" },
        { text = "结束演示", nextScript = "ending" },
    }),
}

scripts.ending = {
    C.clearScene(false),
    C.sprite("black_bg", "white", 0, 0, 1920, 1080, L.background, 0, C.rgba(0, 0, 0, 0)),
    C.fadeIn("black_bg", 2.0, 0, 1),
    C.nvl("感谢观赏"),
    C.wait(2.0),
    C.nvl("古典诗词意境展示系统 - 演示结束"),
    C.pause(),
    C.menu({
        { text = "重新演示", nextScript = "intro" },
        { text = "退出", nextScript = "quit" },
    }),
}

-- 辅助脚本：诗词界面的“返回主菜单”选项跳转到这里，先清场再打开主菜单界面
scripts.poetry_back_to_menu = {
    C.clearScene(true),
    C.screen("mainmenu"),
}

return scripts
