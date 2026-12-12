# 光伏组件串焊外观检测系统 · sunSun（完整版）

Qt 6 桌面端检测软件：接入 VisionMaster 流程做缺陷检测，提供在线检测、历史查询、生产走势、系统配置、用户权限等界面，界面按 Pixso 设计稿还原（窗口 1600×900）。

- 源码目录：`sunSun/`（本文件所在目录）；交付运行包：`../交付包/启智杯队-光伏串焊外观检测-20261116-V1.0/`
- 构建产物：`release/sunSun.exe`；运行包内为 `bin/sunSun.exe`

---

## 一、构建环境

| 项 | 版本/路径 |
|---|---|
| Qt | 6.9.3 `msvc2022_64`（`D:/QtOline/6.9.3/msvc2022_64`） |
| 编译器 | MSVC 14.44.35207（VS 2022 Community） |
| Windows SDK | 10.0.26100.0 |
| VisionMaster | 4.4 SDK，`VM_ROOT` 环境变量可覆盖，默认 `D:/visionmaster/VisionMaster4.4.0` |

```bat
qmake sunSun.pro -spec win32-msvc "CONFIG+=release"
nmake /f Makefile.Release
```

**资源变更必须手动重跑 rcc**：`uiassets.qrc` / `ui_res/*.png` 改动后，qmake 与 nmake 不会自动重编资源，需先执行

```bat
rcc.exe -name uiassets uiassets.qrc -o release\qrc_uiassets.cpp
```

再 `nmake /f Makefile.Release`，否则界面仍是旧切图。

---

## 二、运行参数（开发/自测辅助）

| 参数 | 作用 |
|---|---|
| `--images=<目录>` | 预载本地图像到「本地图像」缩略图条（离线演示） |
| `--detect` | 导入图像后自动执行一次检测 |
| `--probe=<目录>` | 无界面交互自测：只导相机 1 并跑一次检测，逐序列回读缺陷表/缺陷小图后写 `bin/probe.log` 并退出 |
| `--shots=<目录>` | 自动截取各界面截图后退出（UI 比对用） |
| `--exit-after` | 检测/截图完成后自动退出，便于无人值守 |

## 三、运行期配置（`bin/SunSun.ini`）

| 键 | 说明 |
|---|---|
| `vm/solutionPath` | 流程文件，默认 `001.sol`（相对 `bin/`） |
| `detect/minScore` | 缺陷置信度阈值，默认 `0.3` |
| `detect/stitchEnabled` | 是否拼接多帧，默认 `true` |
| `detect/uniformHeight` | 拼接统一帧高；`0` = 按最大帧高自适应，不补黑边 |
| `detect/framesPerStitch` | 每片最多几帧，默认 `4`；除不尽时均衡分片（5 帧 → 3+2，避免 1 帧短片报 `0xE0000510`） |
| `detect/rotate90` | 拼接后是否旋转成横向大图（默认 `true`）；展示、缺陷小图、落盘同步使用横向图 |
| `detect/rotateLeft` | 旋转方向，默认 `true` = 左旋（逆时针）；`false` = 右旋 |
| `detect/modelPath` | DL 模型文件（`.mvbonnx` 对应的 `_Nvidia.bin`）；默认 `data/1/Detect_1_2_202612011941327_V4_Nvidia.bin`，留空则按 `bin/data/1/<方案内模型文件名>` 回落 |
| `save/resRoot` | 结果图根目录，默认 `../res` |
| `comm/*` | 通讯模式、端口、触发指令等 |

默认账号：`SuperAdmin/admin123`（ALL）、`Engineer01/engineer123`（Engineer）、`Operator01/operator123`（Operator）。

---

## 四、2026-11-27 改动记录

### 1. 画布工具条改用图片资源（禁止自绘）
`maininterface.cpp`：工具栏按钮由 `makeToolIcon()` 自绘改为 `uiIcon()` 直读 `ui_res` 切图，图标 28×28、按钮 28×28、工具条高 28、间距 0。
涉及资源：`canvas_zoom_in.png`、`canvas_zoom_out.png`、`canvas_1_1.png`、`canvas_fit.png`。

### 2. 主界面缺陷列表改灰黑交替条格
`theme.h` + `maininterface.cpp`：
- `#defectTable` 背景 `#30333B`、交替行 `#272A30`；
- 删除横向网格线（`setShowGrid(false)`），只保留列间竖线 `rgba(255,255,255,5%)`；
- 表头单独 `horizontalHeader()->setStyleSheet()` 上色（`#table QHeaderView::section` 这类祖先选择器对 `::section` 不生效）。

### 3. 用户配置弹窗表格重做
`dialogs.cpp` / `theme.h` / `widgets.h`：
- 表头底 `#E0E0E0`、竖线 `#B3B3B3`、文字统一 `#666`；行高 35、表头 34；
- 行内输入框中性灰边、高 27；行内「保存/取消」40×22，权限下拉固定宽 208；
- 密码眼睛改为 `QLineEdit` 内嵌 action（`ic_eye_off.png` / `ic_eye_on.png`，对应原 `图片资源/normal/隐藏.png`、`显示.png`）；
- 掩码字符统一为 `X`：新增 `PasswordMaskStyle : QProxyStyle` 覆盖 `SH_LineEdit_PasswordCharacter`（`QProxyStyle` 无 `QObject*` 构造，只能用无参构造）。

### 4. 缺陷检测模型可配置 + 流程层实现
- 系统配置「缺陷检测模型文件」支持浏览选择、保存生效（`detect/modelPath`），留空回落到 `bin/data/1/`；
- `001.sol` **未做任何修改**，模型按流程内部引用路径部署到 `bin/data/1/`：
  `Detect_1_2_202611061739088_V1.mvbonnx`（60.5 MB）、`..._V1_Nvidia.bin`（60.5 MB）、`.modelmanage`、`.modeltestManage`，合计约 116 MB；
- **送检方向修正**：训练图是 22423×3200 横向长条，相机帧为竖拍。拼接后旋转 90° 送检，再用 `QTransform` 逆变换把检测框反算回拼接图坐标；未旋转时置信度仅 5–8%，且矩形检测模块报 `0xE0000511`（取输入 ROI 失败）；
- 拼接高度自适应（`uniformHeight=0`），不再给矮帧补黑边造成变形；
- 多帧解码用 `QThread` 线程池（上限 `idealThreadCount/8`）；
- `--probe` 无人值守自测，日志输出模块级错误与「缺陷类别 + 置信度」。

### 5. 缩略图「查看/放大」图标改用图片资源
`imagebrowser.cpp`：缩略图悬停左上角按钮原为 `makeToolIcon(ZoomIn)` 自绘，改为绘制 `ui_res/ic_zoom.png`（qrc 别名 `ic_zoom`，取自「放大.png」，20×20 白色放大镜）。右上「删除」保持原样。

### 6. 缺陷小图 / 缩略图条：滑动 + 滚轮切换
`widgets.h` / `widgets.cpp`（`DefectThumb`）、`imagebrowser.cpp/.h`、`maininterface.*`、`historypage.*`：
- 统一手势：按下后横向位移 ≥ 阈值且明显大于纵向才判为滑动；滑动时 `setDown(false)` 抑制点击，松手发方向信号；光标 `OpenHand` → `ClosedHand`；点击/双击/查看/删除/滚轮横向滚动保持原行为；
- 缩略图条：左右拖动切上一张/下一张（等价「‹ 上一张 / 下一张 ›」与 ←/→），以按下的那张为基准，首末张自动夹住；
- 缺陷小图：`DefectThumb` 新增 `swiped(int)` 信号，左右滑动切上一条/下一条缺陷，缺陷表行高亮与画布缺陷框同步；超过 3 条时 3 格窗口自动滚动；点缺陷表行、点画布缺陷框也会让窗口跟随；历史查询页共用同一实现；
- 滚轮：缩略图上滚轮向下 = 下一张、向上 = 上一张；缺陷小图上滚轮切上一条/下一条。累计满一格（120）才切一张，触控板小 delta 不连翻，换向清零；`Shift`+滚轮或触控板横滑仍横向滚动缩略图条。

---

## 五、2026-11-28 改动记录

### 1. 每 4 帧拼接一次
`detectioncontroller.cpp/.h`：新增 `detect/framesPerStitch`（默认 4）。
- 输入帧按 N 帧分批，每批独立 `stitchFrames()` + 独立送检；`5 帧 → 4 帧 + 1 帧`，`8 帧 → 2 片`。
- 各片结果按纵向偏移合并，再首尾相接合成一张展示图（主界面/历史查询仍是「一张图 + 一组框」）；
  合成高度超过 4 万像素时等比缩小展示图，检测仍用各片原图，不影响精度。
- 日志逐片输出「第 i/N 片（k 帧）…缺陷、耗时」。

### 2. 模块异常不再判合格
- 某片 DL 模块报错（如 `0xE0000510`）时标记「结果不可信」、计入 `failedBatches`，整体判 **NG**；
- 无缺陷框但存在异常片时，结果图落到 `res/NG/检测异常/`，不写 `res/OK/`；
- 主界面日志追加「N 片模块异常」提示。

### 3. 结果图改 JPEG
多片合成后单张约 3 千 × 4.5 万像素，BMP 单张 130 MB；改为 JPG(92) 后约 22 MB，
`res/拼接/`、`res/OK/`、`res/NG/` 全部改为 `.jpg`，历史详情可直接打开。

### 4. 历史查询筛选改为四类
`historypage.cpp`：`kDefectNames` 由「崩边/裂纹/异物/水滴/脏污」改为
**焊带滑移、焊带偏移、焊带缺失、破片**（与 PDF 四类、`HistoryStore::defectNames()` 一致）；
chip 计数、多选过滤沿用原逻辑。

### 5. 缺陷名归一
`maininterface.cpp::defectDisplayName()`：碎片/破片→`破片`，缺→`焊带缺失`，
滑/溜→`焊带滑移`，偏/移→`焊带偏移`（先判滑移，避免「滑移」被「移」抢走）；其它标签（如「异物」）原样保留。
否则历史表里存「偏焊」，筛选「焊带偏移」永远命中不到。

### 6. 历史页自动刷新
`historypage.cpp::reload()`：结束时间若仍是自动值（用户未改），推进到当前时间再查询。
解决「检测完成后打开历史页，新记录因晚于结束时间而看不到」的问题；搜索按钮也改走 `reload()`。

## 六、2026-12-04 改动记录

### 1. 检测模型升级到 V4
- 模型：`Detect_1_2_202612011941327_V4.mvbonnx` + `_Nvidia.bin`（各约 60.5 MB），部署于 `bin/data/1/`；
- `SunSun.ini` 显式指定 `detect/modelPath=data/1/Detect_1_2_202612011941327_V4_Nvidia.bin`，
  `DetectionController::loadSolution()` 的优先级为「ini 显式路径 → `bin/data/1/<方案内文件名>` → 方案内绝对路径」；
- `001.sol` 仍未修改；模型由流程内 `DL目标检测` 模块加载，换模型只改 ini / 系统配置里的「模型文件」；
- `.modelmanage`、`.modeltestManage` 同步放入 V4 的元数据，V1 模型已从交付包移除。

### 2. 拼接完成后左旋 90° 成横向图
`detectioncontroller.cpp`：
- 每片拼接产物原本是竖拍长条，拼接完成后立即按 `detect/rotateLeft`（默认左旋）旋转 90° 得到横向大图；
- **送检、展示、缺陷小图、历史详情、结果落盘全部使用这张横向图**；缺陷框本身就在横向坐标系内，删掉了原先「送检后再逆变换反算」的一段；
- 多片仍是纵向相接（每片一条横向长带），缺陷框按片加 Y 偏移；
- 日志新增「拼接完成 W×H → 左旋 90° W'×H'」，便于现场核对方向。
- 实测：4 帧 `破片/49` 拼接 2000×14951 → 左旋 14951×2000；8 帧两片均为 22396×2976。

### 3. 缺陷类型统计口径
新增 `defectnames.h`，全工程统一 `canonicalDefectName()`：
- `焊带偏移（前）/（后）`、`偏焊` → **焊带偏移**；`焊带滑移（前）/（后）`、`溜焊` → **焊带滑移**；
  `碎片` → **破片**；`缺焊` → **焊带缺失**；
- `异物` 只做检测与展示（缺陷列表、缺陷小图、结果图照常），**不计入筛选统计**：筛选条仍是四类，
  括号里的数量不统计异物，`HistoryStore::defectNames()` 也只返回四类；
- 历史缺陷表、导出 CSV、结果目录都使用归一后的名字，避免同一类缺陷分裂成多个筛选项。

### 4. 生产走势改为真实数据
`widgets.cpp`（`ProductionChart`）、`dialogs.cpp`（`ProductionDialog`）：
- 删除原来 24 点写死的演示曲线；改为读取 `HistoryStore` 最近 24 小时记录，按小时分桶：
  产量 = 该小时检测片数，良率 = 该小时 OK / 检测数；
- 左轴产量上限按数据取整（4/8/10/20/…），右轴固定 0–100；横轴显示 `HH:00`，最多 8 个刻度并补当前小时；
- 增加图例（产量橙色实线、良率蓝色虚线）、hover 同时显示两条曲线的点与「时间/产量/良率」气泡；
- 标题行显示「近 24 小时：检测 N 片 · OK · NG · 良率 · 平均耗时」，右侧「刷新」重新读盘；
- 无记录时显示「暂无生产数据」空状态，不再画假曲线；
- **窗口自适应裁剪**：24 格里有数据的往往只有末尾 1~2 格，全画会变成一条贴底直线。现在取
  「最后一个有数据的小时」为末格，向前补到至少 6 格（不足则往后补），空时段自动裁掉；
  实测 15 条记录全落在 13:00 时，横轴为 08:00–13:00 六格，13:00 产量升到 15、良率 60%，曲线形状可读。

### 5. 系统配置字段对齐
`systemconfigdialog.cpp::fieldRow()`：行高固定 34px，标签 `AlignLeft|AlignVCenter`、固定 108px 宽、不换行，
控件垂直居中。解决数值框（30px）与下拉框（32px）高度不同导致「边缘阈值/滤波尺寸/阈值方式/极性/低阈值」
行距与基线抖动的问题。

### 6. 历史查询控件补齐
`historypage.cpp/.h`：
- 查询条新增关键字输入框（Glass ID / 结果 / 触发源 / 缺陷名，回车或「搜索」生效，带清空按钮）；
- 「数据导出」：无记录时弹提示（原来静默返回）；导出主 CSV 后，同目录再导出 `*_缺陷明细.csv`
  （一条缺陷一行，含像素/物理坐标与置信度），完成提示里列出两份文件；
- 「查看详情」：点操作列直接弹出拼接大图查看器（`PicturePreviewDialog`，滚轮缩放、双击切「适应窗口 / 1:1」、Esc 关闭）；
- 修复大图读取：`QImageReader::setAllocationLimit(0)`，否则 2 万像素宽的拼接图会被 Qt 的 256 MB 上限拒读，
  历史页误报「拼接大图文件已不存在」。

### 7. 一拼接一序列

`detectioncontroller.cpp/.h`、`maininterface.cpp/.h`、`historypage.cpp`、`historystore.h/.cpp`：
- `RunResult` 新增 `QVector<PieceResult> pieces`（`index / image / stitchedPath / defects / verdict / unreliable / elapsedMs / frames`），
  每片独立判定、独立落盘；**删除「多片首尾相接合成一张大图」的整段逻辑**；
- 画布 `CameraView` 改为持有 `QVector<SeqView> seqs; int cur;`，工具条新增 `‹ 序列 n/N ›`，
  `showCameraView()` 只画 `seqs[cur]`，切序列时缺陷框/小图/列表/统计一起换；
- 历史：遍历 `result.pieces` 每片一条 `HistoryRecord`，新增 `seq` 字段（批次内序号，与 `_s<n>` 文件名一致），
  旧记录无 `seq` 时退化显示行号；JSON 增 "seq" 键；
- 同批多序列同秒完成时 Glass ID 依次往前错一秒：既保证唯一，又让列表里「序列 01」排在「序列 02」上面；
- CSV 导出（主表与缺陷明细）的「序列」列改用真实 `seq`。

### 8. 系统配置全绑定

`appsettings.h`（新增，唯一键名入口）、`systemconfigdialog.cpp/.h`、`mainwindow.cpp`、`historypage.cpp`、`main.cpp`：
- 五页控件全部提升为成员并真正读写：`[ui]` 标题/最大化、`[paths] csvDir`、`[startup] autoStart`（写 `HKCU\...\Run`）、
  `[db] autoClean`、`[save]` 四开关+两质量+四目录、`[clean]` 启用/OK 天数/NG 天数/磁盘剩余、
  `[log]` 四级别/目录/天数/磁盘剩余、`[vision]` 五项视觉参数、`[comm]` 模式/端口/指令/仅本机/采集目录；
- `saveVisionSettings()` → `cfg::setVisionParams()` + `emit visionParamsChanged()` → 主窗口
  `DetectionController::applyVisionParams()` 写进方案内矩形检测/图像滤波/图像二值化三个模块并记日志；
  `loadSolution()` 后按 `[vision] synced` 自动套用，否则读方案真值缓存；
- `SystemConfigDialog::setVisionParams()`：未手动改过参数时，打开配置页回填方案内真实值（方案被替换不会拿旧缓存冒充）；
- `runStartupCleanup()`：历史按保留天数 `pruneOlderThan()`，结果图/日志按天数 + 磁盘剩余清理，结果写入主界面日志；
- 存图页排版：两个保留天数并排、行距收紧，840×600 内可完整显示「硬盘剩余」与说明；滚动条滑块加深。

### 9. 配置页按设计稿收口（2026-12-04 傍晚）

`systemconfigdialog.cpp/.h`、`theme.h`、`widgets.h/.cpp`、`appsettings.h`、`mainwindow.cpp`、`uiassets.qrc`：
- 删除五页全部灰色说明小字（`dbHint` / `cleanHint` / `logCleanHint` / `vmHint` / `modelHint` / `visionHint` / 通讯三条说明）；
- 存图页：四个开关改单列；「存图清除条件设置」六行（启用 + 四种保留 + 硬盘保留），
  新增 `clean/okRenderDays`、`clean/ngRenderDays`，`runStartupCleanup()` 里原图/渲染图各用自己的天数；
- 方案页：删掉「图像源接入」（`m_solEdit` / `m_moduleEdit` 及 `imageSourceSetting` 系列），只留「模型参数」；
  新增 `visionReloadRequested()` 信号 —— 行末链式按钮 → 主窗口 `readVisionParams()` → `setVisionParams()` 回填；
- 控件素材：`ui_res/link_toggle.png`（切换链接备份.png）、`spin_down.png`（Triangle 2 Copy.png）、
  `spin_up.png`（向下三角垂直翻转）、`combo_corner.png`（Triangle Copy.png），入 `uiassets.qrc`；
  `theme.h` 里 `#lightDialog QSpinBox` 打开 up/down-button 并挂三角图，`LightCombo::setArrowPixmap()` 支持切图角标；
- 新增 `unitField()`（数值框 + 框外单位），存图/日志页的「天」「GB」「%」都走它。

### 10. 批量检测 NG 无缺陷（2026-12-07）

`vmsolutionengine.cpp`、`detectioncontroller.cpp/.h`、`maininterface.h/.cpp`、`historystore.h/.cpp`、`historypage.cpp`：

**根因**
1. `applyDetectInput()` / `applyFlowInput()` 把 `QImage::constBits()` + `sizeInBytes()` 直接塞进
   `ImageBaseData`。`QImage` 每行按 4 字节对齐，而 `ImageBaseData` 没有行宽字段、SDK 按 `Width`
   算行跨距；宽度非 4 倍数（22421 / 16471 / 16930 / 16931 …）时逐行错位 1~3 字节，
   DL 模块报 `0xE0000510`，条件检测报 `0xE0000314`。宽度 22420 那片能过，是决定性对照。
2. `m_detectDirect` 是成员变量，某片降级直送后永久置位，后续每片都绕过方案流程 → 整批异常。
3. 方案内「矩形检测1」在长条图上只框一段，作为 DL 的 ROI 会把两侧缺陷裁掉（同样的 3 帧图：
   原样 0 缺陷、整图 ROI 1~2 个）。

**改动**
- 新增 `packGrayscale(QImage)`：按 `width` 逐行 `memcpy` 成紧凑缓冲，替代两处裸指针送图；
- `runOnce` 改为**逐片**三级取数 `feed=3`（流程供图 + DL 整图 ROI）→ `feed=0`（方案原样）→
  `feed=2`（直送 DL），每级失败只影响当前片；删除 `m_detectDirect` 成员；
- 删除原 `m_detectDirect` 的「一次失败即永久降级」逻辑，改为每片重新从首选开始；
- `PieceResult` 增 `issue`；`SeqView` / `CameraView` 增 `unreliable` / `issue`；
  `HistoryRecord` 增 `unreliable` / `issue`（JSON 键同名）；
- `showCameraView()`：无缺陷且 `unreliable` 时，序列标签加「· 检测异常」，缺陷表插一行
  「检测异常（结果不可信）+ 原因」，计数标签加「· 检测异常」；`HistoryPage::showRecord()` 同样处理。

**验证**：21 帧 → 6 序列；修复前 4~5 片异常、缺陷 0；修复后 6 片全部出结果、11 个缺陷
（两相机 12 条历史记录，缺陷总数 1~3），日志无「检测异常」。强制首选 `feed=2` 时
16914 / 16913 宽（非 4 倍数）也能正常检出 1~2 个缺陷，证明对齐问题已消除。

### 11. 序列改为下拉选择，右侧严格跟随当前序列
`maininterface.h/.cpp`、`widgets.h/.cpp`、`theme.h`、`main.cpp`（自测口）：

**问题**：多图检测（16 帧 → 4 序列）时，界面默认停在最后一片；若那片恰好 OK，右侧就是
「缺陷列表（0）+ 三块黑格子」，而全部缺陷藏在别的序列里，看起来像「检不出缺陷」。

**改动**
- 工具条「序列 n/m」静态标签换成 `QComboBox`（`#canvasSeqCombo`，176×22，右侧 ▾ 角标），
  条目文本 `序列 2/4 · NG（3 缺陷）`，NG/异常条目 `Qt::ForegroundRole` 橙色；
  `‹ ›` 保留，三者共用 `applySequence()`；
- 新增 `defaultSequenceToShow()`：第一片 NG / 检测异常优先，全 OK 取最后一片；
- 缺陷列表标题行新增 `m_defectSeqLabel`（`#sectionInfo`）：`序列 n/m · NG · N 类缺陷`，
  `N` 由 `QSet<QString>(names)` 去重得到，悬停显示类别名；
- 无缺陷序列：表格插一行并 `setSpan` 满 10 列「本序列无缺陷（OK）· 该片未检出任何缺陷」，
  标题加「· 本序列无缺陷」；`clearSpans()` 在每次重建前调用，避免合并格残留；
  提示行在 `cellClicked` 里按 `columnSpan > 1` 跳过；
- `DefectThumb` 增 `setHint()`（无图时居中提示）与 `setCoverFit()`（`KeepAspectRatioByExpanding`
  + 裁剪到内容区）；小图裁剪范围由「框 3 倍」改为「横向 1.4 倍、纵向 5 倍，最小 160×120」；
- 切换动作写日志「切换序列：序列 n/m（NG，缺陷 k 个，c 类）」；检测末尾按相机汇总
  「相机n 序列结果：序列1 NG（3 缺陷）…（当前显示序列 n）」；
- `--probe` 自测追加 `MainInterface::sequenceSelfTest()`：逐序列 `applySequence()` 后回读
  缺陷表首列、小图标题、下拉与标题文本，写进 `probe.log`。

**验证**（16 帧，`焊带偏移/7+121+163+267`）：4 序列，序列1/2 NG 各 3 缺陷（1 类焊带缺失），
序列3/4 OK；默认停在序列1；下拉切序列3 → 画布换图、列表 0 + 无缺陷提示行、小图提示；
切序列2 → 表格 3 行（像素 X 2680/2668/7689）、3 张小图可见整条焊带与断点；
`probe.log`：`seq1/2 rows=3 thumbs=3`，`seq3/4 rows=1`。

### 12. 检测移入后台线程（界面不再卡顿）
`mainwindow.h/.cpp`、`detectioncontroller.h/.cpp`、`maininterface.h/.cpp`、
`appconfig.h`、`appsettings.h`、`main.cpp`：

**问题**：`performDetection()` 在主线程同步调 `runOnce()`，16 帧（两台相机 → 8 个序列）
要 20 s 以上，期间窗口完全僵住：不能拖、不能切页签、右下角时钟停走，点「停止检测」也没反应。

**改动**
- `MainWindow::initDetection()` 创建 `QThread m_detectThread`（`detection-worker`）并
  `m_detection->moveToThread()`；控制器改为无 parent（`moveToThread` 的前提），生命周期由
  `~MainWindow()` 收尾。
- `DetectionController` 增加线程转发层：`inWorker()` 判断是否已在所属线程；不在则
  `QMetaObject::invokeMethod(..., Qt::BlockingQueuedConnection)` 转过去执行。
  `initialize / loadSolution / applyModelPath / applyVisionParams / readVisionParams` 全部走这层，
  保证 VM SDK 对象只被一条线程接触。`inWorker()` 在目标线程未运行时回退为「直接执行」，
  避免初始化顺序错误时出现永久等待。
- 异步执行入口：`int runAsync(paths, trigger)` 投递任务并返回 requestId，
  完成后 `emit runFinished(requestId, RunResult)`（`Q_DECLARE_METATYPE` +
  `qRegisterMetaType`，排队连接回主线程）；`isBusy()` 用 `std::atomic_bool`。
- 取消：`cancelAsync()` 置 `std::atomic_bool m_cancelRequested`，`runOnce()` 在每片开头检查，
  命中则 `result.cancelled = true` 并 break —— 已完成的片照常返回，未开始的不再送检。
- 跨线程查询改缓存：`isReady()` / `modelPath()` 读 `m_readyCache` / `m_modelPathCache`
  （`QMutex` 保护），不再每次阻塞转发（按钮可用性判断在主线程高频调用）。
- `cfg::detail` 的 `str/flag/num/put` 统一 `QMutexLocker(&appConfigMutex())`：
  检测线程要读存图目录/压缩比/阈值，而同一个 `QSettings` 对象不能无锁跨线程用。
- `MainInterface::performDetection()` 拆成「收集路径 → 排队 → 投递 → 回调」：
  `startNextCameraDetection()` / `onCameraRunFinished()` / `finishDetection()`，
  两台相机串行（同一套方案不能并行推理），结果回填、历史入库、统计更新都搬到回调里；
  新增信号 `detectionFinished()`（`--probe` 与外部等待用）。
- 页签不再被抢：结果回来只刷新「当前页签对应相机」；只有本次只跑一台相机且当前页签没图时才自动切。
- 上屏降采样：`PieceResult` 增 `displayImage`（检测线程内 `scaledToWidth(6000)`），
  `SeqView` / `CameraView` 增 `display` 字段，`showCameraView()` 用降采样图转 `QPixmap`，
  缺陷框按 `display.width/image.width` 换算；表格数值、缺陷小图裁剪仍用原分辨率。
- 退出路径（`main.cpp` 的 `shutdownAndExit()`）：`cancelAsync()` → 轮询 `isBusy()`
  等当前片跑完（上限 8 s）→ `TerminateProcess()`。不能走正常析构：VM SDK 的 GPU 库在进程
  退出时释放 CUDA 显存池，而 CUDA 上下文属于检测线程，`ExitProcess`/`_Exit` 会触发
  `DllMain(PROCESS_DETACH)` → 访问违例（`MVDCommon!FreePoolCudaMemory`，每次退出都生成
  `bin/sunSun.exe-*.dmp`）；`SUNSUN_NO_THREAD=1` 放回主线程则不复现，据此确认范围。
  日志/历史/结果图均为逐条即时写盘，硬终止不丢数据；`~MainWindow()` 只保留
  `cancelAsync()`（正常路径不会执行到）。
- 检测线程在 `initializeImpl()` 里 `CoInitializeEx(COINIT_MULTITHREADED)`（主线程已由
  QApplication 的 `OleInitialize` 初始化为 STA），`sunSun.pro` 补 `-lole32`。
- 系统配置的模型/视觉参数写入加 `busyGuard`：检测进行中只保存配置并提示
  「检测正在进行，本次改动已保存，将在下次检测生效」，不再让对话框假死等当前片。
- `--probe` 改为等 `detectionFinished()`（另加 10 分钟兜底）再写 `probe.log`。

**验证**（16 帧 × 2 相机）：8 个序列全部出结果，数值与改造前逐条一致（像素 X 5415/7669/8193）；
检测中拖动窗口、切相机页签、展开序列下拉、点停止均即时响应，运行时钟持续递增；
1.1 s 时点停止 → 日志「检测已停止：完成 3/4 片…」+「…耗时 2294.0 ms，已被用户停止」，
统计停在 3 片、序列下拉变「序列 1/3」；检测中点关闭 → 进程 6 s 内正常退出，无崩溃。

### 13. 缺陷列表恢复灰黑交替条格（2026-12-08，纯样式）
`theme.h`、`maininterface.cpp`：

**问题**：主界面「缺陷列表」空表是一整片均匀深灰，和设计稿的斑马格不一致。

**根因**：`#defectTable::item` 一旦被 QSS 接管（原本只为画列分隔竖线），
`alternate-background-color` 就不再自动铺 —— 整表回落到 `background-color` 单色。

**改动**
- `#defectTable::item` 显式给底色 `#272A30`，新增 `#defectTable::item:alternate`
  给 `#30333B`；`#defectTable` 的 `background-color / alternate-background-color` 同步改成同两色
  （`background-color` 决定行未铺满时露出的底，必须与首行同色）。
- `#defectTable::item:hover / :selected` 改用 ID 选择器并排在 `:alternate` 之后，
  否则交替底色会把橙色悬停吃掉。
- 行高与表头高 35 → 28（`kDefectRowHeight`），表头底色改 `#30333B`（与设计稿一致：
  表头比首行浅）、加 `border-bottom: 1px solid #1E2228` 分隔线；占位行 40 → 60（`kDefectFillRows`）。
- `showCameraView()` 填完真实行后补空行到 `kDefectFillRows`，让条格铺满面板
  （空行为空文本，`cellClicked` 里已按 `columnSpan/空文本` 跳过）。
- `sequenceSelfTest()` 只统计非空行，`--probe` 输出维持 `rows=3/3/1/1` 不变。

**验证**：空表采样 `#30333B`(表头) → `#272A30` → `#30333B` 交替、周期 28 px；
3 行缺陷时数据行同样交替、下方继续铺满；悬停仍为 `#523926` 单格高亮；
`--probe` 逐序列 rows/thumbs 与改动前完全一致，退出无 dmp。

### 14. 修复条格消失与拼接图模糊（2026-12-08）

**条格消失（导入图像后右侧变一整片深灰）**
`showCameraView()` 里「该相机还没有结果」的分支是裸 `m_defectTable->setRowCount(0)`：
表体没有任何 item，QSS 的 `#defectTable::item` / `::item:alternate` 就不参与绘制，
整片回退成 `#defectTable` 的单色底。改为统一调用 `fillDefectTablePlaceholder()`
（清空 → 补 60 行空 item → 设行高 → 清选中），构造期与「未检测/无结果」分支共用。

**拼接图模糊（放大后糊）**
上一轮为省 `QImage→QPixmap` 的耗时，在检测线程把上屏图预缩到 6000 宽；
而拼接图是 14950×2000 / 22426×3200，放大或 1:1 时只剩约 40% 分辨率。
现改为：
- `PieceResult::displayImage = modelImage`（不预缩，QImage 隐式共享，不多占内存）；
- 主界面 `m_canvas->setImage(shownImage)`，不再 `QPixmap::fromImage`；
- `CanvasWidget` 增加 `setImage()` 与 `sourceSize()`，绘制分两条路：
  - 目标宽 ≤ 源宽 1/2（适应窗口）：按 1/2 逐级降采样到「不小于目标宽度的 2 的幂」，
    这层结果按源图 cacheKey 缓存（`m_baseCache`），最后再从它平滑落到目标尺寸；
  - 否则（放大 / 1:1）：把可见矩形映射回原图坐标，`drawImage(dRect, m_image, sRect)`
    只缩放可见区域，1:1 即真正的原始像素，且开销与画布面积成正比而非原图面积；
- 缺陷框、hover 坐标、拖拽平移、命中测试全部改用 `sourceSize()`，行为不变。

**验证**：`setImage + fitToWindow + repaint` 77–85 ms（原图 14950×2000，含降采样）；
适应窗口整幅可见、10 档滚轮放大后栅线与焊带纹理清晰可辨；
导入 16 张图未检测时右侧条格铺满；`--probe` rows/thumbs 与改动前一致；关窗无 dmp。

### 15. 软件图标（2026-12-11）

原图为 240×240 白底位图（浅蓝圆角方块 + 深色太阳能板 + 右下对勾）。处理流程：

1. **去底**：从四边泛洪填充亮度 ≥238 的像素为透明（图案内部无白色，不会误伤），
   再对紧邻透明区的半透明白边做 1px alpha 羽化；
2. **两套尺寸稿**：16/24/32 用「线条膨胀 1px」的专用稿（`MaxFilter(3)` 得膨胀域，
   减去原暗域得到环带，环带填墨色 `#343842`），保证缩到任务栏尺寸线条不糊断；
   48 以上用原稿，避免加粗后显得笨重；
3. **ICO**：手写 ICONDIR/ICONDIRENTRY + 每帧 PNG 数据，含 16/24/32/48/64/128/256 七帧；
   `PIL` 的 `save(format="ICO", append_images=...)` 只会保留第一帧，所以改为手工组包。

接入：

- `sunSun.pro`：`win32 { ICON_ASCII = $$clean_path($$getenv(TEMP))/sunSun_app.ico;
  system(copy ...); RC_ICONS = $$ICON_ASCII }` —— 直接给 `RC_ICONS = app.ico` 时
  qmake 会写入含中文的绝对路径（`…\分步骤实现\…`），`rc.exe` 按 ANSI 解析后报
  `RC2135 file not found`，复制到 `%TEMP%` 后用 ASCII 路径即可；
- `uiassets.qrc`：收录 `ui_res/app.png`（256 透明 PNG）；
- `main.cpp`：`app.setWindowIcon(QIcon(":/ui/app.png"))` —— `RC_ICONS` 只决定 exe 文件图标，
  运行期窗口图标（任务栏、Alt-Tab）必须显式设置。

**验证**：`ExtractIconEx` 从新 exe 取 32×32 图标，中心为图案线条、边缘为浅蓝、alpha=255；
运行后任务栏按钮显示浅蓝方块 + 太阳能板 + 对勾（带运行下划线）；关闭无 dmp。
界面左上角仍是 `makeLogoTile()` 自绘的橙色品牌 logo（登录页同款），本轮未动。

---

## 七、验证记录（2026-11-27）

- 编译：MSVC Release，`nmake /f Makefile.Release` 退出码 0，无 error；
- 检测：`破片/49` 四帧拼接后检出 5 框 —— 碎片 85.5%，偏焊 74.6% / 68.7% / 59.2% / 41.6%，落点与图中缺口一致；训练原图直检 95.9%；
- 交互（真机截图核对，运行包内 exe）：
  - 离线 4 张图：1/4 →（下滚 1 格）2/4 →（下滚 2 格）4/4 →（上滚 3 格）1/4，首末张夹住；
  - 检测 5 条缺陷：下滚 1 格 → 表第 2 行高亮、卡片第 2 张选中；再滚 2 格 → 第 3 行；上滚 2 格 → 回第 1 行；
  - 悬停「查看」→ 图像查看浮层正常打开；
- 交付包：345 个文件（347 条目，含空目录 `res/`）/ 196.2 MB（zip）/ `testzip=None`，包内 `bin/sunSun.exe` 1,101,824 字节，SHA256 `92a46e30ff9245902c773dff7836ce9132015dd9a643f0377a39ccc56bc9840f`。

### 2026-11-28 复测

- 8 帧（`破片/875` + `破片/873`）→ 2 片：第 1 片 4 框（异物 95.6%、碎片 88.7%、异物 68.1%、异物 49.4%），
  第 2 片 1 框（碎片 94.9%）；界面显示两段相接的长图，缺陷框 Y 依次 11930 / 12265 / 3177 / 3133 / 24889（第二片已加偏移）。
- 5 帧（`破片/88`）→ 2 片（4 帧 + 1 帧）：两片流程上游均报 `0xE0000511`，降级直送报 `0xE0000510`，
  日志标「本片结果不可信」，整体判 NG；同目录 5 帧一次拼接（`framesPerStitch=5`）时流程正常但同样 0 缺陷，
  说明该样本本身未被模型检出，分批未改变结论。
- `破片/49` 4 帧 → 1 片，仍 5 框（碎片 85.5%，偏焊 74.6/68.7/59.2/41.6%），与分批前一致。
- 历史查询：chip 显示「焊带滑移(0) / 焊带偏移(4) / 焊带缺失(0) / 破片(6)」，
  勾「焊带偏移」得 4 条、勾「焊带滑移」得 0 条；检测后切页即可看到新记录（结束时间自动推进到 09:24:03）。

### 2026-12-04 复测（V4 + 左旋横向图）

- 编译：`nmake /f Makefile.Release` 退出码 0，无 error/LNK 错误。
- `破片/49`（4 帧）：拼接 2000×14951 → 左旋 14951×2000，检出 2 框（破片 64.6%、焊带缺失 42.2%）。
- 8 帧（`破片/875`+`破片/873`）：2 片均为 22396×2976，第 1 片 3 框（破片 81.7%、异物 56.8%、异物 53.1%），第 2 片 1 框（破片 86.7%）。
- `焊带缺失/1032`（5 帧）：均衡切分为 3+2 两片，第 1 片「焊带滑移（后）49.3%」，第 2 片「焊带缺失 63.0%」；不再出现 1 帧片 `0xE0000510`。
- `焊带偏移/121`、`焊带滑移/100`（各 4 帧）：`minScore=0.3` 与 `0.15` 均 0 检出（同条件下 V1 也为 0）。
- 方向对照：同一 4 帧样本左旋与右旋都只出 2 框（破片 64.6% vs 62.6%），左旋与用户要求一致，默认左旋。
- 界面（运行包内 exe 截图核对）：
  - 主界面画布为横向大图，缺陷框落在电池片内容上；3 张缺陷小图裁自横向图，标题为「破片 / 异物 / 异物」；
  - 历史查询：关键字「NG」筛出全部 NG 记录；记录 03 右侧缺陷表 4 行（破片、异物、异物、破片），chip 只显示四类、不统计异物；
  - 「查看详情」弹出横向拼接大图，显示「适应窗口 · 缩放 5%」，滚轮缩放与双击 1:1 可用；
  - 生产走势：摘要「近 24 小时：检测 15 片 · OK 6 · NG 9 · 良率 40.0% · 平均耗时 2037 ms」，横轴自动收成 08:00–13:00 六格，
    13:00 产量 15、良率 60%，图例/双轴/末点刻度正常；悬停弹出「12:00 / 产量 0 片 / 良率 0.0%」；清空记录后显示「暂无生产数据」空状态；
  - 系统配置「方案」页：边缘阈值/滤波尺寸/阈值方式/极性/低阈值 五行标签左对齐、行距一致。
- 序列化：8 帧 → 2 序列，画布「序列 1/2」可切换且只显示一张（22396×2976）；`res/拼接` 下 `_s1/_s2` 各一张；
  历史 2 条（序列 01/02），详情只列该序列缺陷；导出 CSV「序列」列与文件名一致。
- 配置绑定：`[ui] startMaximized=true` 重启后 `showCmd=3`（1920×1032）；`[paths] csvDir` 生效（导出默认目录即该路径）；
  `[save] originQuality=60` 单图 14 MB → 7.8 MB、渲染图开关关闭后无 `*渲染*` 文件；
  `[vision]` 写入方案后重启日志出现「已应用系统配置的视觉参数」。
- 配置页收口复测：五页无灰色小字；存图页单列六行、右侧滚动条拖到底可见「硬盘保留 20 GB」；
  `clean/okRenderDays=1` + `clean/okDays=3650` 时 3 天前的 `OK/渲染`、`NG/渲染` 被删、`OK`、`NG` 保留（日志「结果图 2 张」）；
  方案页链式按钮把 5→8 的临时改动回读成 5；数值框三角与下拉框角标均为设计稿切图。
- 批量检测回归（2026-12-07）：见第 10 节；21 帧 6 序列全部出结果，缺陷 11 个，无异常片。
- 交付包（2026-12-11 18:40 重打包，含软件图标）：345 个文件（347 条目，含空目录 `res/`）/ 196.2 MB（zip）/ `testzip=None`，`bin/sunSun.exe` 1,254,400 字节，
  SHA256 `13ff02800e0541b1e3a23254f4833ec35559a056b03d5dab99d6612ff88a639a`；
  打包前已清空 `res/`（本轮测试的结果图与 `history.json`）与 `bin/` 运行残留（`log`、`ImageTemp`、`UiMapFile`、`GwLoadSolution`、`images_v2.db`、`AwakenGPUToolLog.txt`、`probe.log`、`*.dmp`）。
- 顺带修掉的两处「路径/命名」小问题：SDK 初始化那条日志原本落在 `bin/res/log`（构造函数里 `resRoot` 还是 exe/res 默认值，
  已改为 `initialize()` 一开始就按 `save/resRoot` 解析）；多个序列送检时共用同一个临时 BMP 名（现为 `sunsun_full_<时间戳>_s<n>.bmp`）。

## 八、已知限制

- V4 模型自评 P 90.48% / R 41.76%（训练 127 张），召回偏低：`焊带偏移/121`、`焊带滑移/100` 在 `minScore=0.3` 与 `0.15` 下均 0 检出（V1 同样 0，属模型能力而非本次改动）；
- 「异物」只检测不统计：缺陷列表/缺陷总数仍按真实框计入，筛选条四类的括号数量不含异物；
- 送检强依赖 `rotate90=true`：若更换为竖拍训练的模型，需把该项置 `false`，否则置信度大幅下降；
- 1 帧短片（约 3.6k×2k）在 V4 上易报 `0xE0000510`，因此分批改为均衡切分（5 帧 → 3+2）；单帧输入仍可能失败；
- 分批后个别片段会在流程「矩形检测」取 ROI 时失败（`0xE0000511`），降级直送 DL 也可能失败（`0xE0000510`，
  见 `破片/88` 的两片）；这类片已判 NG + 标「结果不可信」，但该片实际有无缺陷无法由程序确认，需人工复核。
