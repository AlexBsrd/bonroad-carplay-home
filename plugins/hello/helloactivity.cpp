// Minimal activity plugin: validates the whole chain (toolchain, ABI,
// plugin loading, home-screen registration) before writing real screens.
#include "helloactivity.h"

#include <QWidget>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QDateTime>
#include <QDebug>

using namespace spappframework;

static const char *kName = "hello";

HelloProperty::HelloProperty(QStringList &icons)
    : ActivityProperty(QString::fromLatin1(kName), ACTIVITY_TYPE_NORMAL,
                       QSharedPointer<ActivityEventCbk>(), icons,
                       TRIGGER_PRIORITY_DEFAULT, ANM_NONE, RESUME_DEFAULT) {}

QString HelloProperty::getDispString() const { return QStringLiteral("Hello"); }
QSharedPointer<QStringList> HelloProperty::getDependModules() const { return QSharedPointer<QStringList>(new QStringList()); }

HelloActivity::HelloActivity() : QObject(nullptr) {
    qDebug() << "[carscreen][HelloActivity] constructed";
    // Same icon convention as stock plugins (":/<name>images/01_<name>").
    QStringList icons;
    icons << QStringLiteral(":/helloimages/01_hello");
    m_property = QSharedPointer<ActivityProperty>(new HelloProperty(icons));
}

HelloActivity::~HelloActivity() {}

int HelloActivity::onCreat() {
    QWidget *parent = UIManager::getUIHerarchy(UI_HERARCHY_APP);
    QWidget *view = new QWidget(parent);
    view->setGeometry(parent ? parent->rect() : QRect(0, 0, 1920, 720));
    view->setStyleSheet(QStringLiteral(
        "QWidget { background: #10141a; color: #e8eef5; }"
        "QPushButton { background: #2b6cb0; border-radius: 12px; padding: 18px 40px; font-size: 32px; }"));

    QVBoxLayout *lay = new QVBoxLayout(view);
    QLabel *title = new QLabel(QStringLiteral("carscreen — hello"), view);
    title->setStyleSheet(QStringLiteral("font-size: 64px; font-weight: bold;"));
    QLabel *info = new QLabel(QStringLiteral("Plugin chargé le %1")
                              .arg(QDateTime::currentDateTime().toString(QStringLiteral("dd/MM/yyyy HH:mm:ss"))), view);
    info->setStyleSheet(QStringLiteral("font-size: 28px; color: #9fb3c8;"));
    QPushButton *back = new QPushButton(QStringLiteral("Retour"), view);
    QObject::connect(back, &QPushButton::clicked, []() {
        QSharedPointer<ActivityManager> am = ActivityManager::self();
        if (am) am->runDefaultActivty();
    });
    lay->addStretch();
    lay->addWidget(title, 0, Qt::AlignCenter);
    lay->addWidget(info, 0, Qt::AlignCenter);
    lay->addSpacing(40);
    lay->addWidget(back, 0, Qt::AlignCenter);
    lay->addStretch();

    m_property->setUiObj(view);
    view->show();
    return 0;
}

int HelloActivity::onDestory() {
    if (QWidget *w = m_property->getUiObj()) {
        m_property->setUiObj(nullptr);
        delete w;
    }
    return 0;
}

int HelloActivity::onStart() { return 0; }
int HelloActivity::onStop() { return 0; }

QSharedPointer<ActivityProperty> HelloActivity::getProperty() { return m_property; }

#include "helloactivity.moc"
