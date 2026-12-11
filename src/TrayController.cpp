#include "TrayController.h"

#include <QAction>
#include <QApplication>
#include <QIcon>
#include <QWindow>

TrayController::TrayController(QWindow *window, QObject *parent)
    : QObject(parent), m_window(window)
{
    // The installed icon, or the copy built into the program (running from the build folder).
    m_tray.setIcon(QIcon::fromTheme(QStringLiteral("virturun"), QIcon(QStringLiteral(":/icons/virturun-256.png"))));
    m_tray.setToolTip("VirtuRun");

    QAction *showAction = m_menu.addAction("Show window");
    connect(showAction, &QAction::triggered, this, &TrayController::showWindow);

    m_menu.addSeparator();

    QAction *quitAction = m_menu.addAction("Quit");
    connect(quitAction, &QAction::triggered, qApp, &QCoreApplication::quit);

    m_tray.setContextMenu(&m_menu);

    connect(&m_tray, &QSystemTrayIcon::messageClicked, this, &TrayController::showWindow);

    connect(&m_tray, &QSystemTrayIcon::activated, this,
            [this](QSystemTrayIcon::ActivationReason reason) {
                if (reason == QSystemTrayIcon::Trigger)
                    toggleWindow();
            });
}

void TrayController::show()
{
    m_tray.show();
}

void TrayController::notify(const QString &title, const QString &message)
{
    m_tray.showMessage(title, message, QSystemTrayIcon::Information, 8000);
}

void TrayController::showWindow()
{
    m_window->showNormal();
    m_window->raise();
    m_window->requestActivate();
}

void TrayController::toggleWindow()
{
    if (m_window->isVisible())
        m_window->hide();
    else
        showWindow();
}
