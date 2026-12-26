#define SDL_MAIN_USE_CALLBACKS 1

#include <iostream>
#include <memory>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3_ttf/SDL_ttf.h>

#include "core/AudioPlayer.h"
#include "Config.h"
#include "core/Application.h"
#include "SDL3_image/SDL_image.h"

#include "core/Context.hpp"
#include "core/EventBus.h"
#include "DemogameApplication.h"
#include "input/InputMapping.h"
#include "input/InputState.h"

#ifndef GAMEENGINE_HAS_JOYSTICK_BRIDGE
#define GAMEENGINE_HAS_JOYSTICK_BRIDGE 0
#endif

#if GAMEENGINE_HAS_JOYSTICK_BRIDGE
#include "MyJoystickBridge.h"
static MyJoystickBridge joystickBridge;
#endif

// 原主循环里的帧计时与 FPS 统计状态，改为文件级静态变量供 SDL_AppIterate 每帧使用。
static Uint32 lastTick = 0;         // 上一帧时间（毫秒）
static Uint32 lastSecondTick = 0;   // FPS 统计起点
static int frameCount = 0;          // 用于计算 FPS
static double frameTimeAccumulator = 0.0; // 固定步长逻辑累积器

#if _WIN32
	#include <windows.h>
#endif

static void fixed_update(double deltaTime) {
	ApplicationContext::getInstance().get<Application*>("app")->fixed_update(deltaTime);
}
static void update(double deltaTime) {
	ApplicationContext::getInstance().get<Application*>("app")->update(deltaTime);
}
static void draw() {
	ApplicationContext::getInstance().get<Application*>("app")->draw();
}

// SDL 在进入 AppInit 前已完成入口准备（SDL_SetMainReady）。
SDL_AppResult SDLCALL SDL_AppInit(void** appstate, int argc, char* argv[]) {
	*appstate = nullptr;
	(void)argc;
	(void)argv;
#if _WIN32
	SetConsoleOutputCP(65001); // Set console to CP_UTF8
#endif

	Config config = Config();
	ApplicationContext::getInstance().set<Config>("config", config);
	ApplicationContext::getInstance().set<int>("vsync", config.VSYNC); // 供引擎渲染系统读取（引擎不依赖 demo 的 Config 类型）
	//初始化SDL，没有的额外参数，用到会自动初始化
	if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_AUDIO)) {
		// 无显示服务器或无音频设备时：切 dummy 视频驱动、去掉强制音频子系统重试，保证无头环境也能跑逻辑。
		std::cerr << "SDL_Init 失败: " << SDL_GetError() << "，尝试 dummy 无头回退..." << std::endl;
		SDL_Quit();
		SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
		if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
			std::cerr << "无头模式 SDL_Init 仍失败: " << SDL_GetError() << std::endl;
			return SDL_APP_FAILURE;
		}
	}
	AudioPlayer::init();
	TTF_Init();
#if GAMEENGINE_HAS_JOYSTICK_BRIDGE
	if (!joystickBridge.init()) {
		std::cerr << "手柄桥接插件初始化失败" << std::endl;
	}
#endif
	// 创建窗口（失败时再尝试 dummy 无头驱动重建）
	SDL_Window* window = SDL_CreateWindow(config.WINDOW_TITLE.c_str(), config.WINDOW_WIDTH, config.WINDOW_HEIGHT, 0);
	if (!window) {
		std::cerr << "创建窗口失败: " << SDL_GetError() << "，尝试 dummy 驱动..." << std::endl;
		SDL_QuitSubSystem(SDL_INIT_VIDEO);
		SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
		if (SDL_InitSubSystem(SDL_INIT_VIDEO)) {
			window = SDL_CreateWindow(config.WINDOW_TITLE.c_str(), config.WINDOW_WIDTH, config.WINDOW_HEIGHT, 0);
		}
		if (!window) {
			std::cerr << "无头窗口仍创建失败: " << SDL_GetError() << std::endl;
			return SDL_APP_FAILURE;
		}
	}
	SDL_SetWindowResizable(window, config.RESIZEABLE);
	SDL_SetWindowFullscreen(window, config.FULL_SCREEN);
	SDL_Surface* icon = IMG_Load(config.WINDOW_ICON.c_str());
	if (icon) {
		SDL_SetWindowIcon(window, icon);
		SDL_DestroySurface(icon);
	}
	ApplicationContext::getInstance().set("window", window);

	auto app = std::make_unique<DemogameApplication>(); // 可替换；RAII 持有，init 抛异常也会自动释放
	ApplicationContext::getInstance().set<Application*>("app", app.get());
	try {
		app->init();
	} catch (const std::exception& e) {
		ApplicationContext::getInstance().set<Application*>("app", nullptr);
		std::cerr << "Application init 失败: " << e.what() << std::endl;
		return SDL_APP_FAILURE;
	}
	*appstate = app.release(); // 交给 SDL 主回调上下文持有，SDL_AppQuit 统一释放

	lastTick = SDL_GetTicks();
	lastSecondTick = lastTick;
	std::cout << "init success" << std::endl;
	std::cout << "Main loop started after" << SDL_GetTicks() << std::endl;
	return SDL_APP_CONTINUE;
}

// 每次事件到达由 SDL 调用（先于当轮 SDL_AppIterate 执行），不再手动 SDL_PollEvent。
SDL_AppResult SDLCALL SDL_AppEvent(void* appstate, SDL_Event* event) {
	(void)appstate;
	if (!event) {
		return SDL_APP_CONTINUE;
	}
	if (event->type == SDL_EVENT_QUIT) {
		return SDL_APP_SUCCESS;
	}
	if (event->type == SDL_EVENT_WINDOW_RESIZED) {
		auto config = ApplicationContext::getInstance().get<Config>("config");
		auto* window = ApplicationContext::getInstance().get<SDL_Window*>("window");
		SDL_GetWindowSize(window, &config.WINDOW_WIDTH, &config.WINDOW_HEIGHT);
		ApplicationContext::getInstance().set<Config>("config", config);
	}
	InputMapping::handleInput(*event);
	InputState::handleEvent(*event);
#if GAMEENGINE_HAS_JOYSTICK_BRIDGE
	joystickBridge.handleSDLEvent(*event);
#endif
	return SDL_APP_CONTINUE;
}

// 一轮迭代执行一帧逻辑与渲染，不能在这里写死循环。
SDL_AppResult SDLCALL SDL_AppIterate(void* appstate) {
	(void)appstate;
	auto config = ApplicationContext::getInstance().get<Config>("config");
	// 计算帧间隔
	// 事件已由 SDL 在 AppIterate 前分发到 InputMapping；先消费 EventBus，保证本帧逻辑读到当帧事件。
	EventBus::getInstance().consumeEvents();
	if (!ApplicationContext::getInstance().get<Application*>("app")) {
		return SDL_APP_SUCCESS;
	}
	Uint32 now = SDL_GetTicks();
	double deltaTime = static_cast<double>(now - lastTick) / 1000.0;
	lastTick = now;
	// 最大帧间隔限制（秒）：避免拖动窗口/系统休眠恢复后一帧补算过长时间
	constexpr double MAX_FRAME_TIME = 0.25;
	if (deltaTime > MAX_FRAME_TIME) deltaTime = MAX_FRAME_TIME;
	if (deltaTime < 0.0) deltaTime = 0.0;
	//逻辑更新（带固定步长合法性校验与单帧最大子步数上限，防止追帧螺旋）
	frameTimeAccumulator += deltaTime;
	if (config.UPDATE_INTERVAL > 0.0) {
		constexpr int MAX_FIXED_STEPS = 8;
		int steps = 0;
		while (frameTimeAccumulator >= config.UPDATE_INTERVAL && steps < MAX_FIXED_STEPS) {
			fixed_update(config.UPDATE_INTERVAL);
			frameTimeAccumulator -= config.UPDATE_INTERVAL;
			++steps;
		}
		if (frameTimeAccumulator > config.UPDATE_INTERVAL) frameTimeAccumulator = config.UPDATE_INTERVAL;
	} else {
		frameTimeAccumulator = 0.0;
	}
	//帧更新
	update(deltaTime);
	draw();
	//帧率统计
	frameCount++;
	//每秒打印
	if (now - lastSecondTick >= 1000) {
		std::cout << "FPS: " << frameCount << std::endl;
		frameCount = 0;
		lastSecondTick = now;
	}
	InputState::endFrame(); // 本帧逻辑与绘制均已读完 pressed/released，帧尾清空瞬时状态
	return SDL_APP_CONTINUE;
}

void SDLCALL SDL_AppQuit(void* appstate, SDL_AppResult result) {
	(void)appstate;
	(void)result;
	// 只做对称清理；SDL 在本函数返回后会自动调用 SDL_Quit()，这里不要重复调用。
#if GAMEENGINE_HAS_JOYSTICK_BRIDGE
	joystickBridge.shutdown();
#endif
	delete static_cast<Application*>(appstate); // 析构时释放 Scene（触发 System::end）与 RAII 持有的 System
	ApplicationContext::getInstance().set<Application*>("app", nullptr);
	TTF_Quit();
}
