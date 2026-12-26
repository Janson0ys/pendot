# 014 返工：拖系统标题栏没有合并

013 的实现已在工作区（未提交），在它上面改。`docs/specs/013-merge-windows.md` 的规则不变。一键合并、拖灰色顶栏都已通过测试，不要改它们的行为。

## 现象
拖**系统标题栏**到另一个窗口顶部松手，不合并，也没有蓝框。`merge-title`、`merge-title-left`、`merge-behind`、`merge-tabs`、`merge-free`、`merge-ink`、`merge-readonly-title` 都失败。灰色顶栏交给 Windows 自己移动的那条路（`startSystemMove()`）收到的也是同样的消息，所以同样会失效。

## 已经查明的事实
在测试程序里跑 Windows 真正的移动循环（`WM_SYSCOMMAND` / `SC_MOVE`），`windowmove.h` 的 `nativeEventFilter` 收到了 `WM_ENTERSIZEMOVE`、`WM_WINDOWPOSCHANGING`、`WM_WINDOWPOSCHANGED`、`WM_MOVE`、`WM_CAPTURECHANGED`、`WM_EXITSIZEMOVE`，**从来没有收到 `WM_MOVING`**。同一时间，本线程的 `WH_CALLWNDPROC` 钩子能看到 `WM_MOVING` 发给了这个窗口。也就是 Qt 6.12 没有把它转给应用级的过滤器。

## 要求
1. 拖标题栏时能显示蓝框并合并。怎么拿到「正在移动」由你定；用线程钩子的话，只在移动循环期间装，结束、取消、窗口消失和退出时都要卸掉，回调里不能做合并或关窗口。
2. 拉边改大小（`SC_SIZE`，从左边或上边拉时位置也会变）不能当成移动。
3. 从最大化或贴边状态拖标题栏时，Windows 会先还原窗口大小，这种仍算移动。
4. `startSystemMove()` 返回成功但移动循环没有开始时，`begin()` 留下的旧记录会被同一窗口下一次移动沿用，位置和「左右拼满」都可能是旧的。让它不会被沿用。
5. Esc 取消、窗口被盖住、放在纸面上，这些现在是对的，保持。

## 允许改的文件
`windowmove.h`、`tabdrag.h`、`pendot.cpp`、`windowlayout.h`。其他一律不碰，尤其 `QA/`、`design/`、`docs/`、`plugins/`、`Select/`、`*.exe`。不要运行 `build.py --install`，不要启动或结束 SpeedyNote，不要联网，不要 `git add`、提交或打包。

## 验证
```
python build.py
python QA/shapes_test.py
```
界面测试由 Claude 跑：`QA/cases.py` 的 `merge-*`，`QA/probe.cpp` 的 `title` 已改成真正的移动循环。

## 汇报必答
1. 改了哪些文件；2. 两条命令的真实输出（第二条只贴最后一行）；3. 自己决定的地方；4. 已知风险。
