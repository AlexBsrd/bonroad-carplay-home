#pragma once
#include <spappframework/activity.h>

class HomeView;

class X1HomeProperty : public spappframework::ActivityProperty {
public:
    explicit X1HomeProperty(QStringList &icons);
    QString getDispString() const override;
    QSharedPointer<QStringList> getDependModules() const override;
};

// Replaces the stock home (lib/activity/default/libhomelauncher.so).
class X1HomeActivity : public QObject, public spappframework::Activity {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "activity/0.1")
    Q_INTERFACES(spappframework::Activity)
public:
    X1HomeActivity();
    ~X1HomeActivity();
    int onCreat() override;
    int onDestory() override;
    int onStart() override;
    int onStop() override;
    QSharedPointer<spappframework::ActivityProperty> getProperty() override;
private slots:
    void onRestartHome();      // InfoModule::restartHome() / refreshHomeSig(), like HomeLauncher::restartHomeSlot
    void checkRecreated();     // safety net: home back even if the framework does not call onCreat
private:
    void initServices();   // heavy init, run once on the GUI thread (onCreat)
    void connectInfoModule();
    QSharedPointer<spappframework::ActivityProperty> m_property;
    HomeView *m_view = nullptr;
    bool m_servicesReady = false;
};
