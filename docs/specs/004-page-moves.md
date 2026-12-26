# 004 画到一半页面滚动，图形落错地方

003 已验收提交：尖角、居中、让位、间距、图标都通过了真程序测试。先读 `draw.h`、`dashes.h`。

## 现象
- 用钢笔画一个圈，笔不抬，这时滚轮滚动页面，再停满 1 秒：变出来的圆整体偏移，偏移量正好等于滚动的距离。手画的笔迹本来是对的，换成图形后就跑了。
- 画图模式拖矩形，拖到一半滚动页面，再拖到终点松开：起点没有跟着纸走，矩形被压扁。

复现：`QA/cases.py` 的 `hold-scroll`、`hold-scroll-early`、`shape-scroll`（现在失败），对照组 `shape-steps`（现在通过）。GUI 测试由 Claude 跑。`DocumentViewport` 有 `panChanged(QPointF)`（文档坐标）和 `zoomChanged(qreal)` 信号，`selection.h`、`dashes.h` 已在用。

## 期望
- 停住变形：一笔当中页面移动或缩放过，这一笔就不再变形，圆环收起，保留手绘笔迹，位置不变。
- 画图模式：页面移动后，起点仍钉在纸上原来的位置，预览和最后落笔都以它为准；一笔当中缩放变了，就取消这一次拖动，不落笔。
- 笔没有落下时的滚动和缩放不受影响。

## 顺带：删掉为错测试加的代码
003 里 `shape-sharp-arrow` 把箭翼写死成 28 个文档单位，这是测试写错了，已改成从实际笔迹取箭翼末端。箭翼应保持原来的规则：长度按屏幕像素算，和预览一致。请删掉 `Shapes::fitHead`、`Brush::zoom` 和 `shapes_test.cpp` 里专为它加的检查，`put` 里 `prepare` 和 `fit` 的先后按需要恢复。尖角的加点采样（`Shapes::stroke`）保留不动。

## 允许改的文件
`draw.h`、`dashes.h`、`selection.h`、`shapes.h`、`QA/shapes_test.cpp`（后两个只为上面这一条）。别的都不要碰。不要运行 `build.py --install`，不要启动 SpeedyNote，不要联网，不要 `git add` 或提交。

## 验证命令
```
python build.py
python QA/shapes_test.py
```

## 汇报必答
1. 改了哪些文件；2. 两条命令的真实输出；3. 自己决定的地方；4. 已知风险。
