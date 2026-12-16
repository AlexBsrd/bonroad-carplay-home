#pragma once
#include <spappframework/activity.h>

class HelloProperty : public spappframework::ActivityProperty {
public:
    HelloProperty(QStringList &icons);
    QString getDispString() const override;
    QSharedPointer<QStringList> getDependModules() const override;
};

class HelloActivity : public QObject, public spappframework::Activity {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "activity/0.1")
    Q_INTERFACES(spappframework::Activity)
public:
    HelloActivity();
    ~HelloActivity();
    int onCreat() override;
    int onDestory() override;
    int onStart() override;
    int onStop() override;
    QSharedPointer<spappframework::ActivityProperty> getProperty() override;
private:
    QSharedPointer<spappframework::ActivityProperty> m_property;
};
