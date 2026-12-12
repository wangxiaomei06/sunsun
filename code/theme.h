#ifndef THEME_H
#define THEME_H

#include <QString>

// 设计系统（对照 UI 稿 1.1 主界面-空状态）
// 冷灰蓝深色主题：
//   底色 #15171B / 顶栏 #15161A / 灰带 #2F333B~#30343D /
//   图片井 #191B1F / 统计条 #363B45 / 主色橙 #F0742B
namespace theme {

inline QString dark()
{
    return QString::fromUtf8(R"QSS(
/* ===== base ===== */
QMainWindow, QDialog { background-color: #191B1F; }
QWidget { color: #D3DAE3; font-family: "Microsoft YaHei"; }
QToolTip { background: #2A2F38; color: #E7ECF3; border: 1px solid #3F4652; padding: 4px 6px; }

#centralRoot { background-color: #191B1F; }
#mainWindow { background-color: #191B1F; }
/* 窗口最顶部的橙色渐隐条（与 UI 稿一致） */
#accentBar {
    background: qlineargradient(x1:0, y1:0, x2:1, y2:0,
                stop:0 #FD4F3D, stop:0.45 #F76705, stop:1 #FB5A28);
}

/* ===== top bar ===== */
#topBar { background-color: #15161A; border-bottom: 1px solid #101216; }
#appTitle { color: #C4C4C4; font-size: 15px; font-weight: 700; }
/* 导航之间的竖分隔线 */
#navSep { color: #2A2D33; font-size: 13px; }
#navButton {
    background: transparent; border: none; border-bottom: 2px solid transparent;
    color: #BFBFBF; padding: 0 20px; font-size: 13px;
}
#navButton:hover { color: #F2F5FA; background: #1C1F25; }
#navButton:checked {
    color: #FF7500; background: #24262C;
    border-bottom: 2px solid transparent;
}
#navButton:pressed { color: #FF7500; }
#topIconButton {
    background: transparent; border: none; color: #C3CAD5;
    padding: 0; font-size: 14px;
}
#topIconButton:hover {
    background-image: url(:/ui/top_icon_hover.png);
    background-repeat: no-repeat; background-position: center;
}
#topIconButton:pressed {
    background-image: url(:/ui/top_icon_press.png);
    background-repeat: no-repeat; background-position: center;
}
/* 仪表盘与窗口控制之间的竖向分隔线 */
#topDivider { background: #2E3138; border: none; }
#topUserIcon { color: #C3CAD5; font-size: 13px; }
/* 管理员：整块切图按钮（人形+齿轮+「管理员」已烘焙在图内）。
   悬停/按下态用图片资源里的圆角块切图，不自绘颜色 */
#adminImageButton {
    background: transparent; border: none; padding: 0; margin: 0;
}
#adminImageButton:hover {
    background-image: url(:/ui/top_admin_hover.png);
    background-repeat: no-repeat; background-position: center;
}
#adminImageButton:pressed {
    background-image: url(:/ui/top_admin_press.png);
    background-repeat: no-repeat; background-position: center;
}
#adminImageButton::menu-indicator { image: none; width: 0px; height: 0px; }
/* 自绘窗口控制按钮（无边框主窗口）：扁平、无蓝底、无边框 */
#winControlButton, #winCloseButton {
    background: transparent; border: none; color: #C3CAD5;
    font-family: "Segoe UI"; font-size: 18px;
}
#winControlButton:hover, #winCloseButton:hover {
    background-image: url(:/ui/top_icon_hover.png);
    background-repeat: no-repeat; background-position: center;
}
#winControlButton:pressed, #winCloseButton:pressed {
    background-image: url(:/ui/top_icon_press.png);
    background-repeat: no-repeat; background-position: center;
}
#winControlButton:hover { background: #2A2E35; color: #FFFFFF; }
/* 关闭按钮与其它窗口按钮统一使用设计稿的圆角块悬停态（图片资源），不再用红色块 */

/* ===== panels / 灰色分区带 ===== */
/* 左列整体是浅灰带，右列透明；两列之间靠 1px 深色竖线分隔 */
#panel {
    background-color: #30333B;
    border: none;
    border-right: 1px solid #191B1F;
}
#rightPanel { background: transparent; }
/* 分区标题带：模式行 / 本地图像 / 拼接大图 / 缺陷列表 / 缺陷图像 */
#bandHeader {
    background-color: #30333B;
    border: none;
    border-bottom: 1px solid #191B1F;
}
/* 左列灰带之间的细分隔条 */
#bandSep { background-color: #191B1F; border: none; }
#bandSepStrong { background-color: #060607; border: none; }
/* 拼接大图工具条：与左列同色的灰带，紧贴深色画布 */
#canvasBand {
    background-color: #30333B;
    border: none;
    border-top: 1px solid #191B1F;
    border-bottom: 1px solid #191B1F;
}
/* 缺陷列表 / 缺陷图像 容器 */
#sectionFrame {
    background-color: #30333B;
    border: 1px solid #1E2126;
    border-radius: 0;
}
#sectionTitle { color: #F2F2F2; font-size: 13px; font-weight: 700; }
#sectionCaption { color: #A7AFBB; font-size: 11px; }

/* ===== 图像源状态标记（布局占位，模块待接入） ===== */
#vmBadge {
    color: #8E96A3; font-size: 11px; padding: 0 4px;
    border: none; background: transparent;
}
#vmBadge[state="ok"] { color: #98A0AC; }
#vmBadge[state="err"] { color: #D9705C; }
#vmBadge[state="off"] { color: #7D8592; }

/* ===== local image browser ===== */
/* 上下用细分隔条夹住，形成左列灰带里的「本地图像」分区 */
#localImagePanel {
    background-color: #30333B;
    border: none;
    border-top: 2px solid #191B1F;
    border-bottom: 1px solid #060607;
}
#localImageTitle { color: #EDF1F7; font-size: 13px; font-weight: 600; }
#stripNavButton {
    background: transparent; border: 1px solid #4A4C57; border-radius: 2px;
    color: #C9D0DB; font-size: 11px; padding: 3px 12px;
}
#stripNavButton:hover { border-color: #F0742B; color: #F79A5E; }
#stripNavButton:pressed { background: #282C33; }
#stripNavButton:disabled { color: #7B838F; border-color: #3E444E; }
#stripIconButton { background: transparent; border: 1px solid transparent; border-radius: 2px; }
#stripIconButton:hover { background: #3A4049; border-color: #4A505C; }
#stripIconButton:pressed { background: #2A2E36; }
#indexLabel { color: #B4BCC8; font-size: 11px; }
#imageNameLabel { color: #8C949F; font-size: 11px; }
/* 缩略图条：透明底，槽位由 delegate / backdrop 自行绘制在灰带上 */
#filmstrip {
    background: transparent; border: none;
    outline: 0;
}
#filmstrip::item { border: none; background: transparent; }
#stripHint { color: #98A0AC; font-size: 11px; }

/* ===== stats bar ===== */
#statsBar {
    background-color: #393E47; border: none; border-radius: 0;
}
/* 首格「当前检测状态」：左侧压暗的渐隐底 */
#statCellAccent {
    background: qlineargradient(x1:0, y1:0, x2:1, y2:0,
                stop:0 #292D35, stop:1 #393E47);
}
#statValue { color: #FFFFFF; font-size: 20px; font-weight: 600; }
#statValue[big="true"] { font-size: 33px; font-weight: 700; }
#statValue[ng="true"] { color: #F00000; }
#statLabel { color: #D9D9D9; font-size: 12px; }
#statDivider { background-color: #4A4F57; }

/* ===== primary action ===== */
/* 开始检测按钮由 StartButton 自绘（橙色渐变 + 圆形图标），此处仅兜底 */
#startButton {
    background-color: #E8712A; color: #FFFFFF; border: none; border-radius: 4px;
    font-size: 13px; font-weight: 600;
}
#startButton:hover { background-color: #F5822F; }
#startButton:pressed { background-color: #D0621F; }
#startButton[running="true"] { background-color: #8F3B22; }
#startButton[running="true"]:hover { background-color: #A24528; }

/* 次级按钮：hover/click 变实心橙（资源板规范） */
#ghostButton {
    background-color: transparent; border: 1px solid #6A7381; color: #DCE2EA;
    border-radius: 2px; padding: 4px 12px; font-size: 11px;
}
#ghostButton:hover {
    background-color: #FF7500; border-color: #FF7500; color: #FFFFFF;
}
#ghostButton:pressed {
    background-color: #E86A00; border-color: #E86A00; color: #FFFFFF;
}

#toolButton {
    background: transparent; border: 1px solid transparent; color: #C2CAD6;
    border-radius: 2px; padding: 1px 7px; font-size: 12px;
}
#toolButton:hover { border-color: #4A505C; color: #FFFFFF; }
#canvasToolButton { background: transparent; border: 1px solid transparent; border-radius: 2px; color: #C9D2DD; }
#canvasToolButton:hover { background: #3A4049; border-color: #4A505C; }
#canvasToolButton:pressed { background: #2A2E36; }
#canvasToolButton:disabled { color: #5B616B; }
/* 序列导航标签：与「拼接大图」同一条灰带 */
#canvasSeqLabel { color: #E4E9F0; font-size: 11px; }
/* 序列选择下拉：贴在同一条灰带里，尺寸与两侧 ‹ › 按钮齐平 */
#canvasSeqCombo {
    background-color: #3A3F48; border: 1px solid #4E545E; border-radius: 2px;
    color: #E4E9F0; font-size: 11px; padding: 0 18px 0 6px;
}
#canvasSeqCombo:hover { border-color: #6A7280; }
#canvasSeqCombo:disabled { color: #6E7681; border-color: #3A3F48; }
#canvasSeqCombo::drop-down { border: none; width: 16px; }
#canvasSeqCombo QAbstractItemView {
    background: #2E323A; border: 1px solid #4A505C;
    color: #E4E9F0; selection-background-color: #F0742B; selection-color: #FFFFFF;
    padding: 2px;
}
/* 缺陷列表标题行右侧：当前序列 / 判定 / 缺陷类别 */
#sectionInfo { color: #98A1AE; font-size: 12px; }

/* ===== combo / tabs ===== */
QComboBox {
    background-color: #34383F; border: 1px solid #4A4C57; border-radius: 2px;
    color: #E4E9F0; padding: 2px 8px; font-size: 11px;
}
QComboBox:hover { border-color: #5A6270; }
QComboBox::drop-down { border: none; width: 18px; }
QComboBox::down-arrow { image: none; width: 0; height: 0; }
/* 下拉箭头（用 QLabel 叠加绘制，见 MainInterface） */
#comboArrow { color: #B4BCC8; font-size: 10px; background: transparent; }
QComboBox QAbstractItemView {
    background: #2E323A; border: 1px solid #4A505C;
    selection-background-color: #F0742B; selection-color: #FFFFFF;
}
QTabBar { background: transparent; }
QTabBar::tab {
    background: transparent; color: #AEB5C0; padding: 3px 14px;
    border: 1px solid transparent; border-radius: 2px; font-size: 11px;
}
QTabBar::tab:selected { background: #4E5561; color: #F0F0F0; border: 1px solid #5A6270; }
QTabBar::tab:hover { color: #E6EAF0; }
/* 相机切换：容器保留底色；页签全部由切图绘制（见下方 UI 资源段）。
   注意：此处不能再给 ::tab 设 color/font-size，否则 hover 时控件文字会
   叠加在切图自带的「相机1/相机2」文字上形成重影。 */
#cameraTabs {
    background: #2A2E36; border: 1px solid #4A4F57; border-radius: 2px;
}

)QSS"
        R"QSS(
/* ===== tables ===== */
QTableWidget, QTableView {
    background-color: #30333B; alternate-background-color: #30333B;
    gridline-color: #3A3F48; color: #DFE5ED; border: none;
    selection-background-color: #523926; selection-color: #FFE0C4;
}
QTableWidget::item { padding: 2px 6px; }
/* 悬停只做极轻微提亮：默认会用高亮色铺满整格，空表会出现一块橙色*/
QTableWidget::item:hover, QTableView::item:hover { background-color: #523926; }
QTableWidget::item:selected, QTableView::item:selected {
    background-color: #523926; color: #FFE0C4;
}
QHeaderView { background-color: #2F323A; border: none; }
QHeaderView::section {
    background-color: #2F323A; color: #B5BBC8; border: none;
    border-right: 1px solid #3A3F48; border-bottom: 1px solid #484C53;
    padding: 4px 8px; font-size: 12px; font-weight: 700; text-align: left;
}
QHeaderView::section:vertical {
    background-color: #2F323A; color: #98A1AE; border-right: 1px solid #3A3F48;
    padding: 2px 4px; font-size: 10px;
}
QTableCornerButton::section { background: #2F323A; border: none; }
/* 历史查询记录表：交替行底色 */
#historyTable { alternate-background-color: #272A30; }
/* 主界面缺陷表：设计稿为灰黑交替条格，表头与次行同色（#30333B），首行压深（#272A30）。
   实测 Qt 的 :alternate 落在第 1 行（0 基的奇数行），所以底色给深、:alternate 给浅，
   空表第一行才是深条，表头（#30333B）与它之间有清晰分界 */
#defectTable { background-color: #272A30; alternate-background-color: #30333B; }
/* 一旦 ::item 被 QSS 接管，alternate 行色不再自动铺，必须显式给 :alternate，
   否则整片只剩 background-color 单色（空表就是一块均匀的深灰，看不出条格）*/
#defectTable::item {
    background-color: #272A30;
    border-right: 1px solid rgba(255, 255, 255, 5%);
}
#defectTable::item:alternate { background-color: #30333B; }
/* 悬停/选中的 ID 选择器必须写在 :alternate 之后，否则行底色会把高亮吃掉 */
#defectTable::item:hover { background-color: #523926; }
#defectTable::item:selected { background-color: #523926; color: #FFE0C4; }
/* 表头底色（#30333B）在 maininterface.cpp 里单独套，Qt 的祖先选择器对 ::section 不生效 */

/* ===== scrollbar ===== */
QScrollBar:vertical { background: #1B1E23; width: 10px; margin: 0; }
QScrollBar::handle:vertical { background: #4A525E; border-radius: 5px; min-height: 24px; }
QScrollBar::handle:vertical:hover { background: #5A6270; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
QScrollBar:horizontal { background: #1B1E23; height: 10px; margin: 0; }
QScrollBar::handle:horizontal { background: #4A525E; border-radius: 5px; min-width: 24px; }
QScrollBar::handle:horizontal:hover { background: #5A6270; }
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; }

/* ===== 历史查询 ===== */
/* 设计稿：查询条比内容区更深一档，与顶部导航形成层次 */
#queryBar { background-color: #1C1E23; border: none; border-bottom: 1px solid #14161A; }
#queryBar QLabel { color: #CDD3DC; font-size: 12px; }
/* 查询条按钮：设计稿为灰色实心块、无描边 */
#queryButton {
    background-color: #4A4F57; border: none; border-radius: 2px;
    color: #E9EDF4; font-size: 12px; padding: 0;
}
#queryButton:hover { background-color: #575D67; }
#queryButton:pressed { background-color: #43474E; }
/* 时间区间：一个盒子装起止时间，视觉上是一整个控件 */
#rangeBox { background-color: #2F333B; border: 1px solid #4A4F57; border-radius: 2px; }
#rangeBox QDateTimeEdit {
    background: transparent; border: none; color: #C6CBD3; font-size: 11px; padding: 0;
}
#rangeBox QDateTimeEdit::drop-down { border: none; width: 0px; }
#rangeBox QLabel { color: #AEB5C0; font-size: 11px; }
/* 历史查询关键字输入框（深色查询条内） */
#histKeyword {
    background-color: #2F333B; border: 1px solid #4A4F57; border-radius: 2px;
    color: #E4E9F0; font-size: 12px; padding: 0 8px;
}
#histKeyword:focus { border-color: #F0742B; }
/* 设计稿筛选条：蓝色细边框容器 + 复选框（勾选框用现有切图） */
#histFilterBar {
    background: transparent; border: none;
    margin: 8px 12px 4px 12px;
}
#histFilterChip { color: #D6DCE5; font-size: 11px; background: transparent; spacing: 6px; }
#histFilterChip::indicator {
    width: 16px; height: 16px; border: none; background: transparent;
    image: url(:/ui/check_off_dark.png);
}
#histFilterChip::indicator:checked { image: url(:/ui/check_on_dark.png); }

/* ===== log ===== */
#logPanel { background-color: #191B1F; border-top: 1px solid #2C313A; }#logBar { background-color: #2B2F36; border-bottom: 1px solid #1B1E23; }
/* 日志条左侧橙色竖条 */
#logAccent { background-color: #F76900; border: none; }
#logTitle { color: #D9D9D9; font-size: 12px; }
#logToggle { background: transparent; border: none; color: #D9D9D9; font-size: 14px; }
#logToggle:hover { color: #F79A5E; }
#logTable { background-color: #272A30; alternate-background-color: #2C3036; }

/* ===== status bar ===== */
QStatusBar { background-color: #0E0E0F; border-top: 1px solid #23262C; }
QStatusBar QLabel { color: #A9AEB8; font-size: 12px; padding: 0 10px; }
QStatusBar::item { border: none; }
#statusSep { color: #333842; }

/* ===== generic inputs / buttons ===== */
QPushButton {
    background-color: #3A404A; border: 1px solid #4B525E; border-radius: 2px;
    color: #E2E7EF; padding: 5px 14px; font-size: 11px;
}
QPushButton:hover { background-color: #454C57; border-color: #5A6270; }
QPushButton:pressed { background-color: #333942; }

/* 顶栏用户菜单（图3）：深灰面板、无图标、四项等距 */
QMenu { background: #2B2F35; border: 1px solid #464C56; color: #E9EBEF; padding: 3px; }
QMenu::item { padding: 8px 22px; border-radius: 0; font-size: 13px; min-width: 78px; }
QMenu::item:selected { background: #3A4049; color: #FFFFFF; }
QMenu::item:disabled { color: #8A9099; }
QMenu::separator { height: 1px; background: #434A55; margin: 4px 8px; }

QLineEdit {
    background: #2E323A; border: 1px solid #4A505C; border-radius: 2px;
    color: #E4E9F0; padding: 5px 8px; selection-background-color: #F0742B;
}
QLineEdit:focus { border-color: #F0742B; }
QSpinBox {
    background: #2E323A; border: 1px solid #4A505C; border-radius: 2px;
    color: #E4E9F0; padding: 3px 6px;
}
/* 数值框：步进按钮收成 0 宽，避免 QSS 三角箭头在某些 DPI 下渲染成黑块 */
QSpinBox::up-button, QSpinBox::down-button {
    width: 0; height: 0; background: transparent; border: none;
}
QSpinBox::up-arrow, QSpinBox::down-arrow { image: none; width: 0; height: 0; }
QDateTimeEdit {
    background: #2E323A; border: 1px solid #4A505C; border-radius: 2px;
    color: #DCE2EA; padding: 3px 8px;
}
QDateTimeEdit::drop-down { border: none; width: 18px; }
QCheckBox { color: #D6DCE5; spacing: 6px; font-size: 11px; }
QCheckBox::indicator {
    width: 14px; height: 14px; border: 1px solid #5A6270;
    border-radius: 2px; background: #2E323A;
}
QCheckBox::indicator:checked { background: #F0742B; border-color: #F0742B; }

/* ===== chips ===== */
#chip {
    background: #383D46; border: 1px solid #4A505C; border-radius: 11px;
    color: #C2CAD6; padding: 3px 14px; font-size: 11px;
}
#chip:hover { border-color: #5A6270; color: #EDF1F7; }
#chip:checked { background: #43301F; border-color: #F0742B; color: #F5A867; }

/* ===== dialogs (dark) ===== */
#darkDialog { background-color: #15171B; }
#dialogTitle { color: #F2F5FA; font-size: 15px; font-weight: 600; }
#dialogSub { color: #98A0AC; font-size: 11px; }

/* ===== 缩略图放大查看浮层 ===== */
#previewBar { background-color: #272A30; border: none; border-bottom: 1px solid #1B1E23; }
#previewTitle { color: #F0F4FA; font-size: 12px; font-weight: 600; }
#previewCaption { color: #A7AFBB; font-size: 11px; }
#previewStage { background-color: #0E0F12; }
#previewImage { color: #6E7683; font-size: 12px; }
#darkDialog QToolButton {
    border: 1px solid transparent; border-radius: 2px;
    color: #C6CDD8; font-size: 20px; background: transparent;
}
#darkDialog QToolButton:hover { background: #2A2F38; border-color: #3A404A; color: #FFFFFF; }
#darkDialog QToolButton:disabled { color: #4A5058; }
/* ===== UI 资源切图：页签 / 图片按钮 / 复选框 ===== */
/* 切图自带文字，所有状态都必须隐藏控件文字，避免悬停重影 */
#cameraTabs::tab, #cameraTabs::tab:hover, #cameraTabs::tab:selected {
    color: transparent; font-size: 0px;
}
#cameraTabs::tab {
    width: 80px; height: 32px; padding: 0; margin: 0; border: none;
    border-image: url(:/ui/tab_cam1_normal.png);
}
#cameraTabs::tab:first { border-image: url(:/ui/tab_cam1_normal.png); }
#cameraTabs::tab:first:selected { border-image: url(:/ui/tab_cam1_selected.png); }
#cameraTabs::tab:first:hover:!selected { border-image: url(:/ui/tab_cam1_hover.png); }
#cameraTabs::tab:last { border-image: url(:/ui/tab_cam2_normal.png); }
#cameraTabs::tab:last:selected { border-image: url(:/ui/tab_cam2_selected.png); }
#cameraTabs::tab:last:hover:!selected { border-image: url(:/ui/tab_cam2_hover.png); }
QPushButton#imgSearchBtn {
    border: none; background: transparent; color: transparent;
    border-image: url(:/ui/search_normal.png);
}
QPushButton#imgSearchBtn:hover { border-image: url(:/ui/search_hover.png); }
QPushButton#imgSearchBtn:pressed { border-image: url(:/ui/search_click.png); }
QPushButton#imgSearchBtn:disabled { border-image: url(:/ui/search_disable.png); }
QPushButton#imgExportBtn {
    border: none; background: transparent; color: transparent;
    border-image: url(:/ui/export_normal.png);
}
QPushButton#imgExportBtn:hover { border-image: url(:/ui/export_hover.png); }
QPushButton#imgExportBtn:pressed { border-image: url(:/ui/export_click.png); }
QPushButton#imgExportBtn:disabled { border-image: url(:/ui/export_disable.png); }
QPushButton#imgTrendBtn {
    border: none; background: transparent; color: transparent;
    border-image: url(:/ui/trend_normal.png);
}
QPushButton#imgTrendBtn:hover { border-image: url(:/ui/trend_hover.png); }
QPushButton#imgTrendBtn:pressed { border-image: url(:/ui/trend_click.png); }
QPushButton#imgTrendBtn:disabled { border-image: url(:/ui/trend_disable.png); }
QCheckBox::indicator {
    width: 16px; height: 16px; border: none; background: transparent;
    image: url(:/ui/check_off_dark.png);
}
QCheckBox::indicator:checked { image: url(:/ui/check_on_dark.png); }
QCheckBox::indicator:disabled { image: url(:/ui/check_off_light.png); }

)QSS");
}

// 系统配置弹窗为浅色主题（与设计稿一致）
inline QString light()
{
    return QString::fromUtf8(R"QSS(
/* 无原生边框：1px 边框由 QSS 画，避免与自绘标题条形成双标题栏 */
#lightDialog {
    background-color: #F2F3F5;
    border: 1px solid #B8B8B8;
}
#lightDialog QLabel { color: #3C3C3C; background: transparent; font-size: 12px; }

/* ===== 弹窗统一外壳（对齐设计稿）：橙线 + 深灰标题条 + 浅灰内容 + 浅灰页脚 ===== */
#lightDialog QWidget#dlgTitleBar {
    background: #23262A;
    border: none;
}
#lightDialog QWidget#dlgAccent { background-color: #F0631A; border: none; }
#lightDialog QWidget#dlgAccentBottom { background-color: #F0631A; border: none; }
#lightDialog QLabel#dlgTitleText {
    color: #E6E6E6; font-size: 12px; background: transparent;
}
#lightDialog QToolButton#dlgClose {
    background: transparent; border: none; border-radius: 2px;
}
#lightDialog QToolButton#dlgClose:hover { background: #3A3F48; }
#lightDialog QWidget#dlgBody { background-color: #FFFFFF; }
/* 消息/确认弹窗（设计稿）：白色消息体、无标题条，仅右上角关闭 */
#lightDialog QWidget#msgBody { background-color: #FFFFFF; }
#lightDialog QToolButton#msgClose { background: transparent; border: none; border-radius: 2px; }
#lightDialog QToolButton#msgClose:hover { background: #EFEFEF; }
#lightDialog QWidget#dlgFooter {
    background-color: #E9EAEC; border: none; border-top: 1px solid #D2D3D5;
}
#lightDialog QWidget#dlgFooter QPushButton {
    background: #D9D9D9; border: 1px solid #C6C6C6; border-radius: 2px;
    color: #3C3C3C; min-width: 92px; max-width: 92px;
    min-height: 26px; max-height: 26px; padding: 0; font-size: 12px;
}
#lightDialog QWidget#dlgFooter QPushButton:hover {
    background: #CBCBCB; border-color: #B6B6B6;
}
#lightDialog QWidget#dlgFooter QPushButton:pressed { background: #BFBFBF; }
#lightDialog QLabel#formLabel { color: #444444; font-size: 12px; background: transparent; }
#lightDialog QLabel#formGroupTitle {
    color: #1F1F1F; font-size: 13px; font-weight: 600; background: transparent;
}
#lightDialog QLabel#formHint { color: #8A8A8A; font-size: 11px; background: transparent; }
/* 数值框右侧的单位（天 / % / GB）：与框内文字同色同字号 */
#lightDialog QLabel#unitLabel { color: #444444; font-size: 12px; background: transparent; }
#lightDialog QFrame#iconField {
    background: #FFFFFF; border: 1px solid #D8D8D8; border-radius: 2px;
}
#configHeader { background-color: #FFFFFF; border-bottom: 1px solid #E6E6E6; }
#configTitle { color: #333333; font-size: 13px; font-weight: 600; }
#configBody { background-color: #FFFFFF; }
#configFooter { background-color: #F7F7F7; border-top: 1px solid #E6E6E6; }
#configNav {
    background-color: #EFEFF1; border: none; border-right: 1px solid #DDDDDF;
    outline: 0; font-size: 12px;
}
#configNav::item { padding: 8px 18px; color: #6A6A6A; }
#configNav::item:selected {
    background-color: #FFFFFF; color: #1F1F1F; font-weight: 600;
}
#configNav::item:hover { color: #1F1F1F; }
#configStack { background-color: #FFFFFF; }
#configPage { background-color: #FFFFFF; }
#groupTitle { color: #1F1F1F; font-weight: 600; font-size: 13px; }
#fieldLabel { color: #5A5A5A; font-size: 12px; }

#lightDialog QLineEdit {
    background: #FFFFFF; border: 1px solid #D8D8D8; border-radius: 2px;
    color: #333333; padding: 4px 8px; font-size: 12px; min-height: 22px;
    selection-background-color: #E8712A;
}
#lightDialog QLineEdit:focus { border-color: #E8712A; }
#lightDialog QSpinBox {
    background: #FFFFFF; border: 1px solid #D8D8D8; border-radius: 2px;
    color: #333333; padding: 3px 24px 3px 6px; font-size: 12px; min-height: 22px;
}
/* 上下箭头（设计稿：右手边一对米色小三角）。素材来自界面提供的切图：
   向下直接用 Triangle 2 Copy.png，向上取其垂直翻转，颜色尺寸一致。 */
#lightDialog QSpinBox::up-button {
    subcontrol-origin: border; subcontrol-position: top right;
    width: 18px; height: 11px; margin: 3px 2px 0 0;
    background: transparent; border: none;
}
#lightDialog QSpinBox::down-button {
    subcontrol-origin: border; subcontrol-position: bottom right;
    width: 18px; height: 11px; margin: 0 2px 3px 0;
    background: transparent; border: none;
}
#lightDialog QSpinBox::up-button:hover, #lightDialog QSpinBox::down-button:hover {
    background: #F2F2F2;
}
#lightDialog QSpinBox::up-arrow { image: url(:/ui/spin_up.png); width: 8px; height: 6px; }
#lightDialog QSpinBox::down-arrow { image: url(:/ui/spin_down.png); width: 8px; height: 6px; }
/* 方案页每行末尾的链式按钮（图5 切图本身自带方框，不再叠加底色边框） */
#lightDialog QToolButton#visionLink {
    background: transparent; border: none; padding: 0;
}
#lightDialog QComboBox {
    background: #FFFFFF; border: 1px solid #D8D8D8; border-radius: 2px;
    color: #333333; padding: 4px 24px 4px 8px; font-size: 12px; min-height: 22px;
}
/* 箭头由 LightCombo::paintEvent 自绘，这里清空原生子控件 */
#lightDialog QComboBox::drop-down { width: 0; border: none; }
#lightDialog QComboBox::down-arrow { image: none; width: 0; height: 0; }
#lightDialog QComboBox QAbstractItemView {
    background: #FFFFFF; border: 1px solid #D8D8D8;
    selection-background-color: #F5E4D8; selection-color: #333333;
}
#lightDialog QCheckBox { color: #3C3C3C; font-size: 11px; }
#lightDialog QCheckBox::indicator { width: 16px; height: 16px; }

/* 浅色表格（用户配置等弹窗内） */
#lightDialog QTableWidget, #lightDialog QTableView {
    background-color: #FFFFFF; alternate-background-color: #F7F7F7;
    gridline-color: #EAEAEA; color: #333333; border: none;
    selection-background-color: #FFF1E6; selection-color: #333333;
}
/* 浅色弹窗表格：覆盖深色主题的 item:hover，避免悬停整行变黑遮住文字与眼睛图标 */
#lightDialog QTableWidget::item:hover, #lightDialog QTableView::item:hover {
    background-color: transparent;
}
#lightDialog QTableWidget::item:selected, #lightDialog QTableView::item:selected {
    background-color: #FFF1E6; color: #333333;
}
/* 图5：表体只保留行分隔线，不画竖网格 */
#lightDialog QTableWidget::item, #lightDialog QTableView::item {
    border-bottom: 1px solid #F0F0F0;
}
#lightDialog QHeaderView { background-color: #ECECEC; }
#lightDialog QHeaderView::section {
    background-color: #ECECEC; color: #333333; font-size: 12px;
    border: none; border-right: 1px solid #FFFFFF; border-bottom: 1px solid #DDDDDD;
    padding: 5px 10px;
}
/* 用户配置表（组合 2814）：整表文字 #666，表体只留列竖线 #CCC，不画横向行线 */
#lightDialog QTableWidget#userTable {
    color: #666666; selection-background-color: #FFF1E6; selection-color: #666666;
}
#lightDialog QTableWidget#userTable::item {
    border-bottom: none; border-right: 1px solid #CCCCCC;
}

#lightDialog QPushButton {
    background: #E9E9E9; border: 1px solid #CFCFCF; border-radius: 2px;
    color: #4A4A4A; padding: 0 14px; font-size: 12px; min-height: 24px;
}
#lightDialog QPushButton:hover { background: #DEDEDE; border-color: #BFBFBF; }
#lightDialog QPushButton#configPrimary {
    background: #E8712A; border: 1px solid #D4661F; color: #FFFFFF;
}
#lightDialog QPushButton#configPrimary:hover { background: #F5822F; }

#lightDialog QScrollArea { background: #FFFFFF; border: none; }
#lightDialog QScrollArea > QWidget > QWidget { background: #FFFFFF; }
#lightDialog QScrollBar:vertical { background: #F4F4F4; width: 10px; }
#lightDialog QScrollBar::handle:vertical {
    background: #BEBEBE; border-radius: 5px; min-height: 24px;
}
#lightDialog QScrollBar::handle:vertical:hover { background: #A9A9A9; }
#lightDialog QScrollBar::add-line:vertical,
#lightDialog QScrollBar::sub-line:vertical { height: 0; }

/* ===== UI 资源切图：浅色弹窗按钮 / 复选框 ===== */
#lightDialog QPushButton#imgOkBtn {
    border: none; background: transparent; color: transparent;
    border-image: url(:/ui/ok_normal.png);
}
#lightDialog QPushButton#imgOkBtn:hover { border-image: url(:/ui/ok_hover.png); }
#lightDialog QPushButton#imgOkBtn:pressed { border-image: url(:/ui/ok_click.png); }
#lightDialog QPushButton#imgCancelBtn, #lightDialog QPushButton#imgDelBtn {
    border: none; background: transparent; color: transparent;
    border-image: url(:/ui/cancel_normal.png);
}
#lightDialog QPushButton#imgCancelBtn:hover, #lightDialog QPushButton#imgDelBtn:hover {
    border-image: url(:/ui/cancel_hover.png);
}
#lightDialog QPushButton#imgCancelBtn:pressed, #lightDialog QPushButton#imgDelBtn:pressed {
    border-image: url(:/ui/cancel_click.png);
}
#lightDialog QPushButton#imgPickBtn { border-image: url(:/ui/pick_normal.png); }
#lightDialog QPushButton#imgPickBtn:hover { border-image: url(:/ui/pick_hover.png); }
#lightDialog QPushButton#imgPickBtn:pressed { border-image: url(:/ui/pick_click.png); }
#lightDialog QPushButton#imgAddBtn { border-image: url(:/ui/add_normal.png); }
#lightDialog QPushButton#imgAddBtn:hover { border-image: url(:/ui/add_hover.png); }
#lightDialog QPushButton#imgAddBtn:pressed { border-image: url(:/ui/add_click.png); }
#lightDialog QPushButton#imgDelBtn { border-image: url(:/ui/del_normal.png); }
#lightDialog QPushButton#imgDelBtn:hover { border-image: url(:/ui/del_hover.png); }
#lightDialog QPushButton#imgDelBtn:pressed { border-image: url(:/ui/del_click.png); }
#lightDialog QPushButton:disabled { border-image: none; }
#lightDialog QCheckBox::indicator {
    width: 16px; height: 16px; border: none; background: transparent;
    image: url(:/ui/check_off_light.png);
}
#lightDialog QCheckBox::indicator:checked { image: url(:/ui/check_on_light.png); }
)QSS");
}

} // namespace theme

#endif // THEME_H
