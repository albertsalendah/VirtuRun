#include "TrayController.h"

#include <QAction>
#include <QApplication>
#include <QIcon>
#include <QPainter>
#include <QPixmap>
#include <QWindow>

// Used when the icon theme has no suitable icon.
static QIcon makeFallbackIcon()
{
    QPixmap pm(64, 64);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#3DDC84"));
    p.drawRoundedRect(QRectF(16, 4, 32, 56), 6, 6);
    return QIcon(pm);
}

TrayController::TrayController(QWindow *window, QObject *parent)
    : QObject(parent), m_window(window)
{
    m_tray.setIcon(QIcon::fromTheme("smartphone", makeFallbackIcon()));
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
