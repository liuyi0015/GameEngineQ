# AI不要修改这个文件


1. **禁止修改 `README.md`**，日志应记录在“logs/AI_Log.md”，或者自己的工作区。
2. **根 `CMakeLists.txt` 是显式登记制，不是 glob**：新增插件/游戏必须手动加一行 `add_subdirectory(plugins/XXX)`，否则 configure 扫不到、`unknown target`。
3. System之间**显式顺序、立即生效、不藏后台状态**。
4. `Scene` **不拥有** `System*`：析构和 `end()` 只会调用 `system->end()`，绝不 `delete`。System 先声明。反过来写时一旦测试断言抛异常栈展开，`~Scene()` 会调用已析构 System 的 `end()`，直接 `0xc0000005` 崩溃。
5. **资源释放总原则：手动释放、哪个文件创建就哪个文件释放，清晰优先于自动回收**。引擎不引入隐藏的 deleter / 自动析构释放器 / 引用计数后台回收。
6. 运行时键鼠模拟容易出问题，AI调试时间长，优先交给人去测试。