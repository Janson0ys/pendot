# 001 图形识别与平滑（纯计算部分）

## 目标和背景
本仓库是 SpeedyNote 2.0.0-alpha1 的一个 Qt 6.12.1 插件（C++20，`-fno-rtti -fno-exceptions`）。接下来要加两个功能：
- 手写停住约一秒，歪的笔迹变成标准图形或顺滑曲线；
- 画图模式：选一种图形，拖出来就是标准图形。

这张任务单**只做几何计算**，不碰界面和输入事件。第二张任务单会调用它。

先读：
- `vendor/reference/inksnap/index.ts` 和 `index.test.ts`（MIT）：一笔画的图形识别，算法以它为准；
- `vendor/reference/fit-curve/fit-curve.js`（MIT）：Schneider 三次贝塞尔拟合；
- `build.py`：编译命令、头文件路径和环境变量怎么设；
- `dashes.h`：现有代码风格（紧凑、英文注释、少而准）。

## 只允许新增或修改这些文件
- `shapes.h`（新增）
- `QA/shapes_test.cpp`、`QA/shapes_test.py`（新增）
- `THIRD_PARTY.md`（新增：两份参考的名称、地址、版权行和 MIT 许可全文）

不要改别的文件，不要动 `plugins/`、`Select/`、`*.exe`、`design/`、`DESIGN.md`、`vendor/`。不要 `git add` 或提交，把改动留在工作区。不要联网下载。

## 接口（第二张任务单会照这个调用，名字和语义不能变）

`shapes.h`：只有头文件，只依赖 QtCore/QtGui 的 `QPointF`、`QPolygonF`、`QList` 和标准库，不出现 `QWidget`、`QObject`、`Q_OBJECT`、全局可变状态。

```cpp
namespace Shapes {
enum class Kind { None, Line, Arrow, Arc, CurvedArrow, Circle, Ellipse, Rectangle, Diamond, Triangle, Polygon, Curve };
struct Result {
    Kind kind = Kind::None;
    QPolygonF outline;   // the shape as one pen path, ready to be written point by point
    QPolygonF head;      // arrows only: barb, tip, barb. Written as a second stroke. Empty otherwise.
    bool closed = false; // outline ends where it starts
    explicit operator bool() const { return kind != Kind::None; }
};
Result recognise(const QPolygonF &ink, qreal minSize = 24);          // a finished stroke, in screen pixels
Result draw(Kind kind, const QPointF &from, const QPointF &to);      // the shape mode: dragged from one point to another
}
```

### `recognise`
1. 先照 inksnap 判断：直线、箭头、弧、弯箭头、矩形（可倾斜，接近水平时摆正）、椭圆（可倾斜，接近圆时变正圆）、菱形、三角形、四到六边形。菱形以外的四边形、五边形、六边形都返回 `Polygon`。
2. inksnap 返回 null 时不要直接放弃，改成**平滑**，返回 `Kind::Curve`：
   - 先找真正的拐角（折线的尖角要保留，不能被抹圆），在拐角处分段；
   - 每段如果基本是直的，就拉成直线段；否则去抖后用 Schneider 拟合成光滑曲线，段内切线连续；
   - 起点和终点保持在原位置（允许 1 像素以内误差）；
   - 去掉手抖，但不能改变形状：正弦波的波峰数量不变，峰谷高度变化不超过 10%。
3. 笔迹包围盒对角线小于 `minSize`、少于 3 个有效点、含非有限数时返回 `None`。坐标里的 NaN/Inf 点跳过。
4. 接近闭合但认不出图形的（比如 8 字、花瓣）也走平滑，首尾不强行接上，除非首尾距离小于对角线的 5%。
5. 5000 个点以内，一次调用在普通电脑上不超过 5 毫秒。

### `draw`
`from`、`to` 是拖动的起点和终点（任意方向）。
- `Line`：两点连线。`Arrow`：箭头尖在 `to`，箭头长度 = 总长的 18%，限制在 10 到 28 像素之间，张角左右各 26 度。
- `Rectangle`、`Ellipse`：以两点为对角的包围盒。`Triangle`：同一包围盒里的等腰三角形，顶点在 `from` 那一侧的水平边中点，底边在 `to` 那一侧。
- `Circle`：以 `from` 为角、边长取宽高中较大的那个，方向跟着拖动方向走。
- `Diamond` 也支持（包围盒四边中点）。
- 其他种类，或拖动不足 6 像素：返回 `None`。水平或竖直的极扁拖动不能产生 NaN；矩形、椭圆、三角形的宽或高小于 2 像素时返回 `None`。

### 采样要求（两个函数都一样）
- `outline` 会被逐点写成真正的笔迹，所以弯的部分相邻点间距不超过 2.5 像素，直的部分不超过 12 像素；相邻点不重合（间距大于 0.05 像素）。
- 所有角点必须精确出现在点列里。
- 闭合图形的最后一点等于第一点。

## 测试
`QA/shapes_test.cpp` 是独立的控制台程序，`python QA/shapes_test.py` 负责编译（输出放 `build/`）、运行并在失败时返回非零。至少包括：
- 把 `index.test.ts` 里和识别有关的用例移植过来（多边形命名、`fitOutline`、`shapePath` 不用）；
- 带手抖（固定随机种子，每种图形至少 200 个样本，大小 60 到 600 像素，随机倾斜，手抖幅度为大小的 1% 到 3%，快慢不均）的直线、箭头、圆、椭圆、矩形、三角形，打印每种的识别正确率。目标都在 95% 以上；**达不到就如实报告数字，不要改测试去凑**；
- 不该变成图形的：螺旋、8 字、正弦波、Z 字折线、写得较大的字母 a、e、S、M。检查它们返回 `Curve`，且满足上面的端点、拐角、波峰要求；
- `draw` 的每种图形、四个拖动方向、极小和极扁的拖动；
- 采样要求对所有结果逐一检查；
- 空输入、单点、全部重合的点、含 NaN 的点、5000 点耗时。

## 交差前必须跑通
```
python QA/shapes_test.py
python build.py
```
（`build.py` 只是确认没弄坏现有插件，`shapes.h` 现在还没人引用。）
编译 `shapes_test.cpp` 时打开 `-Wall -Wextra`，不能有警告。

## 汇报必答
1. 改了哪些文件；
2. 两条验证命令和真实输出（含各图形识别率）；
3. 任务单没写、你自己决定的地方；
4. 已知风险：哪些画法容易认错，给出具体例子。
