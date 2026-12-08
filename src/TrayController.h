#pragma once

#include <QMenu>
#include <QObject>
#include <QSystemTrayIcon>

class QWindow;

class TrayController : public QObject
{
    Q_OBJECT
public:
    explicit TrayController(QWindow *window, QObject *parent = nullptr);

    void show();

    // Brings the main window to the front.
    void showWindow();

    // Tray click: hides the window if it is showing, otherwise brings it to the front.
    void toggleWindow();

    // Shows a tray notification; clicking it opens the main window.
    void notify(const QString &title, const QString &message);

private:

    QWindow *m_window;
    QSystemTrayIcon m_tray;
    QMenu m_menu;
};
