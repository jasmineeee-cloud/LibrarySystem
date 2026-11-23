#include "theme.h"
void applyTheme(QApplication &app){
    app.setStyle("Fusion");
    app.setStyleSheet(R"(
        QWidget { font-family:'Microsoft YaHei UI';font-size:13px;color:#20334b; }
        QWidget#LoginWindow, QWidget#centralwidget { background:#f3f6fb; }
        QDialog { background:#f3f6fb; }
        QWidget#readerFields, QScrollArea#readerScroll, QScrollArea#readerScroll > QWidget { background:#f3f6fb; }
        QComboBox, QSpinBox, QDateEdit { background:white;color:#20334b;border:1px solid #c6d3e2;border-radius:5px;padding:7px; }
        QDateEdit:disabled, QComboBox:disabled { background:#eef2f7;color:#77869a; }
        QComboBox QAbstractItemView { background:white;color:#20334b;selection-background-color:#d6e7f9;selection-color:#173b64; }
        QGroupBox { border:1px solid #c6d3e2;border-radius:6px;margin-top:12px;padding-top:12px; }
        QGroupBox::title { subcontrol-origin:margin;left:12px;padding:0 4px; }
        QFrame#brandFrame { background:#173b64;border-radius:16px; }
        QFrame#brandFrame QLabel { color:#e9f2ff;background:transparent; }
        QLabel#brandTitle { font-size:32px;font-weight:700;color:white; }
        QLabel#brandTag { font-size:14px;color:#b8d4f5; }
        QLabel#brandNote { font-size:16px;color:#d4e3f7; }
        QFrame#loginCard { background:white;border:1px solid #dce5f0;border-radius:16px; }
        QLabel#loginTitle { font-size:27px;font-weight:600; }
        QLabel#loginSubtitle, QLabel#loginFootnote, QLabel#welcomeLabel, QLabel#pageDescription, QLabel#statusLabel { color:#62748a; }
        QLabel#errorLabel { color:#a33c32; }
        QLineEdit { background:white;border:1px solid #c6d3e2;border-radius:6px;padding:10px;color:#20334b;selection-background-color:#2463a5;selection-color:white; }
        QLineEdit:focus { border:2px solid #3879bb;padding:9px; }
        QLineEdit:disabled { background:#eef2f7;color:#77869a; }
        QPlainTextEdit, QTextEdit, QTextBrowser { background:white;color:#20334b;border:1px solid #c6d3e2;border-radius:6px;padding:7px;selection-background-color:#2463a5;selection-color:white; }
        QPlainTextEdit:focus, QTextEdit:focus, QTextBrowser:focus { border:2px solid #3879bb;padding:6px; }
        QPlainTextEdit:disabled, QTextEdit:disabled, QTextBrowser:disabled { background:#eef2f7;color:#526278; }
        QPushButton { background:#2463a5;color:white;border:0;border-radius:6px;padding:10px 20px; }
        QPushButton:hover { background:#1c518b; }
        QPushButton:disabled { background:#91aac5; }
        QPushButton#logoutButton, QPushButton#refreshButton { background:white;color:#245d97;border:1px solid #c6d3e2; }
        QLabel#roleLabel { color:#2463a5;font-weight:600; }
        QLabel#appTitle { font-size:24px;font-weight:700; }
        QLabel#pageTitle { font-size:23px;font-weight:600; }
        QListWidget#navigation { background:#173b64;border:0;border-radius:10px;padding:12px 8px;outline:none;min-width:150px;max-width:180px; }
        QListWidget#navigation::item { color:#dceaff;padding:14px 16px;margin:3px;border-radius:6px; }
        QListWidget#navigation::item:selected { background:#315d8d;color:white; }
        QFrame[metricCard="true"] { background:white;border:1px solid #dce5f0;border-radius:9px; }
        QLabel[metricValue="true"] { font-size:26px;font-weight:600;color:#173b64; }
        QLabel[metricLabel="true"] { color:#62748a; }
        QTableWidget { color:#20334b;background:white;alternate-background-color:#f1f5fa;border:1px solid #dce5f0;gridline-color:#e3eaf2;selection-background-color:#d6e7f9;selection-color:#173b64; }
        QHeaderView { background:#e6eef8; }
        QHeaderView::section { background:#e6eef8;color:#244566;padding:11px 8px;border:0; }
        QTableWidget::item { padding:4px; }
        QCheckBox { spacing:8px;background:white; }
        QCheckBox::indicator { width:16px;height:16px;background:white;border:1px solid #8ba0b8;border-radius:3px; }
        QCheckBox::indicator:disabled { background:#e8edf3;border-color:#c6d3e2; }
        QCheckBox::indicator:checked { background:#2463a5;border-color:#2463a5; }
    )");
}
