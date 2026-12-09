#include "theme.h"
#include <QPalette>
void applyTheme(QApplication &app) {
    app.setStyle("Fusion");
    QPalette p;
    p.setColor(QPalette::Window, QColor("#071a27"));
    p.setColor(QPalette::WindowText, QColor("#e8f2f8"));
    p.setColor(QPalette::Base, QColor("#0c2231"));
    p.setColor(QPalette::AlternateBase, QColor("#102b3b"));
    p.setColor(QPalette::Text, QColor("#e8f2f8"));
    p.setColor(QPalette::Button, QColor("#123548"));
    p.setColor(QPalette::ButtonText, QColor("#e8f2f8"));
    p.setColor(QPalette::Highlight, QColor("#15516c"));
    p.setColor(QPalette::HighlightedText, QColor("#e8f2f8"));
    p.setColor(QPalette::ToolTipBase, QColor("#123548"));
    p.setColor(QPalette::ToolTipText, QColor("#e8f2f8"));
    p.setColor(QPalette::PlaceholderText, QColor("#88a4b6"));
    p.setColor(QPalette::Disabled, QPalette::Text, QColor("#6b899c"));
    p.setColor(QPalette::Disabled, QPalette::ButtonText, QColor("#6b899c"));
    app.setPalette(p);
    app.setStyleSheet(R"(
 QWidget {font-family:'Microsoft YaHei UI';font-size:14px;color:#e8f2f8;}
 QWidget#centralwidget,QWidget#appWorkspace,QWidget#dashboardRoot,QWidget#dashboardBody,QDialog {background:#071a27;}
 QLabel {background:transparent;}
 QFrame#appSidebar {background:#081621;border-right:1px solid #173e52;}
 QLabel#sidebarBrand {font-size:23px;font-weight:700;color:#e8f2f8;}
 QFrame#appToolbar {background:#0b2231;border:1px solid #173e52;border-radius:10px;}
 QFrame#dashboardCard,QFrame[metricCard="true"] {background:#0c2231;border:1px solid #173e52;border-radius:12px;}
 QLabel#dashboardTitle {font-size:27px;font-weight:700;}
 QLabel#dashboardSectionTitle {font-size:18px;font-weight:600;}
 QLabel#dashboardMuted,QLabel#dashboardStatus,QLabel[metricLabel="true"] {color:#88a4b6;}
 QLabel[dashboardMetric="true"],QLabel[metricValue="true"] {font-size:30px;font-weight:700;color:#e8f2f8;}
 QLabel#dashboardNotice {background:#102c3d;border:1px solid #193e50;border-radius:8px;padding:14px;}
 QPushButton,QToolButton {background:#123548;color:#bce8fa;border:1px solid #24546c;border-radius:7px;padding:9px 15px;}
 QPushButton:hover,QToolButton:hover {background:#19485f;border-color:#22b6e8;}
 QPushButton:pressed,QPushButton:checked {background:#15516c;color:#49c5ee;}
 QPushButton:disabled,QToolButton:disabled {background:#102735;color:#607f92;border-color:#193847;}
 QPushButton[dashboardTile="true"] {background:#102c3d;text-align:left;padding:16px;font-size:15px;}
 QPushButton#homeNavigationButton {background:#103549;text-align:left;color:#22b6e8;font-weight:600;}
 QPushButton#homeNavigationButton:!checked {background:#081621;border-color:#173e52;color:#a8bfcd;}
 QPushButton#sidebarLogoutButton {background:transparent;color:#88a4b6;}
 QLineEdit,QPlainTextEdit,QTextEdit,QTextBrowser,QSpinBox,QDateEdit,QComboBox {background:#0c2737;color:#e8f2f8;border:1px solid #245067;border-radius:6px;padding:8px;selection-background-color:#15516c;selection-color:#ffffff;}
 QLineEdit:focus,QPlainTextEdit:focus,QTextEdit:focus {border:1px solid #22b6e8;}
 QLineEdit:disabled,QSpinBox:disabled,QDateEdit:disabled,QComboBox:disabled {color:#6b899c;background:#102532;}
 QComboBox QAbstractItemView,QListWidget#readingCategoryList {background:#0c2231;color:#e8f2f8;selection-background-color:#15516c;selection-color:white;}
 QGroupBox {border:1px solid #173e52;border-radius:8px;margin-top:12px;padding-top:16px;}
 QGroupBox::title {subcontrol-origin:margin;left:14px;padding:0 5px;color:#bce8fa;}
 QMenu {background:#0c2231;color:#e8f2f8;border:1px solid #24546c;padding:5px;}
 QMenu::item {padding:9px 24px;} QMenu::item:selected {background:#15516c;}
 QTreeWidget#groupedNavigation {background:#081621;border:0;outline:none;}
 QTreeWidget#groupedNavigation::item {color:#a8bfcd;padding:9px 3px;border-radius:5px;}
 QTreeWidget#groupedNavigation::item:selected {background:#103549;color:#22b6e8;}
 QTreeWidget#groupedNavigation::item:hover {background:#102c3d;}
 QListWidget#navigation {background:#081621;border:0;outline:none;padding:0;}
 QListWidget#navigation::item {color:#a8bfcd;padding:10px 12px;margin:2px 0;border-radius:6px;}
 QListWidget#navigation::item:selected {background:#103549;color:#22b6e8;}
 QListWidget#navigation::item:hover {background:#102c3d;}
 QTableWidget {background:#0c2231;alternate-background-color:#102b3b;color:#e8f2f8;border:1px solid #173e52;gridline-color:#173e52;selection-background-color:#15516c;selection-color:white;}
 QHeaderView::section {background:#102c3d;color:#88a4b6;border:0;padding:10px 8px;}
 QTableWidget::item {padding:5px;}
 QScrollArea {border:0;background:#071a27;}
 QScrollBar:vertical {background:#081621;width:9px;} QScrollBar::handle:vertical {background:#245067;min-height:30px;border-radius:4px;} QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical {height:0;}
 QCheckBox {background:transparent;spacing:8px;}
 QCheckBox::indicator {width:16px;height:16px;border:1px solid #528098;background:#0c2737;border-radius:3px;}
 QCheckBox::indicator:checked {background:#22b6e8;border-color:#22b6e8;}
 QTabWidget::pane {border:1px solid #173e52;background:#071a27;}
 QTabBar::tab {background:#0c2231;color:#88a4b6;padding:10px 18px;} QTabBar::tab:selected {background:#103549;color:#22b6e8;}
 QLabel#pageTitle {font-size:23px;font-weight:600;} QLabel#pageDescription {color:#88a4b6;}
 QFrame#brandFrame {background:#0c2737;border-radius:14px;} QFrame#loginCard {background:#0c2231;border:1px solid #173e52;border-radius:14px;}
 QLabel#brandTitle {font-size:30px;font-weight:700;} QLabel#brandTag,QLabel#brandNote {color:#88a4b6;} QLabel#loginTitle {font-size:25px;font-weight:600;}
 QToolTip {background:#123548;color:#e8f2f8;border:1px solid #24546c;}
 )");
}
