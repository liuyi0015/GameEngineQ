local C = require("helpers")

local scripts = {}

scripts.onboot_script = {
    C.preloadImage("logo", "assets/images/bg/logo.jpg"),
    C.sprite("logo", "logo", 0, 0, 1920, 1080, C.LAYER.background, 1, C.rgba(1, 1, 1, 0)),
    C.fadeIn("logo", 1.5, 0, 1),
    C.wait(1.5),
    C.fadeOut("logo", 0.8, 1, 0),
    C.wait(1.0),
    C.remove("logo"),
    C.screen("mainmenu"),
}

scripts.start_game_script = {
    C.clearScene(false),
    C.jump("preStory1"),
}

return scripts
