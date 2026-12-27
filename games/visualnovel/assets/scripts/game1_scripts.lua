-- 主线剧情：改编自 OpenVisualNovel vn/scripts/game1_scripts.lua（纯数据命令步骤，无闭包）
local C = require("helpers")
local L = C.LAYER

local scripts = {}

-- ==================== 开场场景 ====================
scripts.preStory1 = {
    C.preloadImage("game_bg", "assets/images/bg/game_bg.jpg"),
    C.preloadImage("流萤", "assets/images/char/流萤.jpg"),
    C.preloadImage("芙芙", "assets/images/char/芙芙.jpg"),
    C.nvl("春天来了，樱花盛开的季节..."),
    C.pause(),
    C.sprite("game_bg", "game_bg", 0, 0, 1920, 1080, L.background, 0, C.rgba(1, 1, 1, 0)),
    C.fadeIn("game_bg", 2.0, 0, 1),
    C.nvl("校园里弥漫着淡淡的花香，正是表白的好时节。"),
    C.wait(2.0),
    C.nvl("今天，你决定要向心仪的女孩们表达自己的心意..."),
    C.pause(),
    C.nvl("首先，去寻找流萤的身影吧..."),
    C.pause(),
    C.jump("meet_liuying"),
}

-- ==================== 遇见流萤 ====================
scripts.meet_liuying = {
    C.sprite("流萤", "流萤", 600, 200, 400, 600, L.foreground, 1, C.rgba(1, 1, 1, 0)),
    C.slideX("流萤", -200, 600, 1.5),
    C.fadeIn("流萤", 1.5, 0, 1),
    C.say("流萤", "啊，是你呀！好久不见~"),
    C.pause(),
    C.say("", "看着流萤温柔的笑容，你的心跳不由自主地加快了。"),
    C.pause(),
    C.say("", "（深呼吸）是时候说出来了..."),
    C.pause(),
    C.menu({
        { text = "向她告白", nextScript = "confess_liuying" },
        { text = "邀请她做朋友", nextScript = "friend_liuying" },
    }),
}

-- ==================== 向流萤告白 - 被拒绝 ====================
scripts.confess_liuying = {
    C.say("", "你深吸一口气，鼓起勇气开口..."),
    C.pause(),
    C.say("", "「流萤，我...我喜欢你！请和我交往！」"),
    C.pause(),
    C.setColor("流萤", C.rgba(1, 0.8, 0.8, 1)),
    C.shake("流萤"),
    C.say("流萤", "诶？！这...这个..."),
    C.wait(0.5),
    C.say("流萤", "对不起...我已经有喜欢的人了..."),
    C.pause(),
    C.say("", "流萤低下头，声音很轻但很坚定。"),
    C.pause(),
    C.say("流萤", "他一直都在我身边，是我一直默默喜欢着的人..."),
    C.pause(),
    C.say("", "你的心沉了下去。原来，她心中早已有人。"),
    C.pause(),
    C.say("流萤", "但是，还是很感谢你的心意。我们...还能做朋友吗？"),
    C.pause(),
    C.say("", "你勉强挤出一丝笑容，点了点头。"),
    C.pause(),
    C.rotate("流萤", 1.5, 0, 180),
    C.fadeOut("流萤", 1.5, 1, 0),
    C.wait(0.5),
    C.say("", "告别流萤后，你来到了操场另一边..."),
    C.jump("meet_fufu"),
}

-- ==================== 与流萤做朋友 ====================
scripts.friend_liuying = {
    C.say("", "「流萤，我们做朋友吧！一起出去玩怎么样？」"),
    C.pause(),
    C.say("流萤", "好呀！当然可以~"),
    C.pause(),
    C.say("", "流萤欣然答应了。你心里有些高兴。"),
    C.pause(),
    C.say("", "几天后，你想找流萤一起玩..."),
    C.pause(),
    C.say("流萤", "啊，抱歉呢，我今天已经有约了..."),
    C.pause(),
    C.say("", "又是这样。每次想找她，她总是已经有安排了。"),
    C.pause(),
    C.say("", "也许，她是和那个喜欢的人在一起吧..."),
    C.pause(),
    C.remove("流萤"),
    C.say("", "你独自走在校园里，不知不觉来到了操场..."),
    C.pause(),
    C.jump("meet_fufu"),
}

-- ==================== 遇见芙芙 ====================
scripts.meet_fufu = {
    C.sprite("芙芙", "芙芙", 900, 200, 400, 600, L.foreground, 2, C.rgba(1, 1, 1, 0)),
    C.slideX("芙芙", 1500, 900, 1.5),
    C.fadeIn("芙芙", 1.5, 0, 1),
    C.wait(0.5),
    C.say("芙芙", "哎呀？这不是你吗~"),
    C.wait(1.5),
    C.say("", "芙芙正站在樱花树下，看到你后露出了狡黠的笑容。"),
    C.pause(),
    C.say("", "她的眼神里闪烁着让人捉摸不透的光芒。"),
    C.pause(),
    C.menu({
        { text = "向她告白", nextScript = "confess_fufu" },
        { text = "邀请她做朋友", nextScript = "friend_fufu" },
    }),
}

-- ==================== 向芙芙告白 - 被吓跑 ====================
scripts.confess_fufu = {
    C.say("", "看着芙芙那神秘的笑容，你决定赌一把..."),
    C.pause(),
    C.say("", "「芙芙，我...我有话想对你说！」"),
    C.pause(),
    C.say("芙芙", "嗯？什么呀这么严肃~"),
    C.pause(),
    C.say("", "「我...我喜欢你！从第一次见到你就...」"),
    C.pause(),
    C.setColor("芙芙", C.rgba(1, 0.7, 0.7, 1)),
    C.shake("芙芙"),
    C.say("芙芙", "诶诶诶？！等等等等！！"),
    C.wait(1.5),
    C.say("芙芙", "这、这也太突然了吧！我还没准备好..."),
    C.pause(),
    C.say("", "芙芙的脸瞬间涨得通红，慌乱地后退了几步。"),
    C.pause(),
    C.say("芙芙", "对、对不起！我先走了！"),
    C.pause(),
    C.say("", "话音未落，芙芙已经转身跑开了，只留下你一个人站在原地。"),
    C.slideX("芙芙", 900, 2420, 1.5),
    C.fadeOut("芙芙", 1.5, 1, 0),
    C.wait(2.0),
    C.say("", "「被...被讨厌了吗...」"),
    C.pause(),
    C.remove("芙芙"),
    C.jump("lonely_swing_ending"),
}

-- ==================== 与芙芙做朋友 ====================
scripts.friend_fufu = {
    C.say("", "「芙芙，我们做朋友吧！以后一起玩~」"),
    C.pause(),
    C.say("芙芙", "哈哈，好啊~你这人还挺有趣的~"),
    C.pause(),
    C.say("", "芙芙爽快地答应了。你心里一阵欢喜。"),
    C.pause(),
    C.say("", "然而，之后每次你想找芙芙玩..."),
    C.pause(),
    C.say("芙芙", "啊啦~今天不行哦，我有别的事呢~"),
    C.pause(),
    C.say("", "永远都是这样。你永远都约不到她。"),
    C.pause(),
    C.say("", "也许，对她来说，你只是个普通朋友罢了。"),
    C.pause(),
    C.remove("芙芙"),
    C.say("", "夕阳西下，你独自一人走在校园里..."),
    C.pause(),
    C.jump("lonely_swing_ending"),
}

-- ==================== 孤独荡秋千结局 ====================
scripts.lonely_swing_ending = {
    C.remove("流萤"),
    C.remove("芙芙"),
    C.pause(),
    C.preloadImage("秋千", "assets/images/char/秋千.png"),
    C.sprite("秋千", "秋千", 0, 0, 1920, 1080, L.foreground, 3, C.rgba(1, 1, 1, 1)),
    C.fadeIn("秋千", 1.5, 0, 1),
    C.nvl("不知不觉，你来到了操场的秋千旁。"),
    C.wait(1.5),
    C.remove("game_bg"),
    C.rectBox("grey_overlay", 0, 0, 1920, 1080, C.rgba(0.3, 0.3, 0.35, 0.4), L.ui, 0),
    C.nvl("夕阳的余晖洒在空荡荡的秋千上。"),
    C.pause(),
    C.nvl("你缓缓坐上秋千，轻轻地前后摇晃着。"),
    C.float("秋千", 3.0, 12.0),
    C.pause(),
    C.nvl("周围很安静，只有风吹过樱花树的沙沙声。"),
    C.pause(),
    C.nvl("花瓣一片片飘落，落在你的肩头。"),
    C.pause(),
    C.nvl("「果然...还是一个人吗...」"),
    C.pause(),
    C.nvl("无论是告白还是做朋友，最终的结果都是一样的。"),
    C.pause(),
    C.nvl("流萤已经有了喜欢的人，芙芙也总是避而远之。"),
    C.pause(),
    C.nvl("你想要靠近她们，却始终无法真正走进她们的世界。"),
    C.pause(),
    C.nvl("秋千越荡越高，风在耳边呼啸。"),
    C.pause(),
    C.nvl("仿佛这样就能把心中的苦涩都吹散一般。"),
    C.pause(),
    C.nvl("樱花飞舞的天空下，只有一个孤独的身影在轻轻摇晃。"),
    C.pause(),
    C.nvl("「也许...这就是我的命运吧...」"),
    C.pause(),
    C.nvl("你闭上眼睛，任由秋千带着你在空中划出孤独的弧线。"),
    C.pause(),
    C.nvl("【结局：孤独一人】"),
}

return scripts
