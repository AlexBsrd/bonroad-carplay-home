// Reconstructed interface of the Sunplus "spappframework" (libappframework.so.1)
// used by the BONROAD / QD505-QD517 BMW Linux head unit firmware.
//
// Rebuilt from exported symbols, vtables and disassembly of the original
// firmware v3.0.7 (2026-11-23). Only what is needed by an activity plugin is
// declared. Layouts are ABI-critical: do not reorder virtuals or change sizes.
#pragma once

#include <QObject>
#include <QSharedPointer>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QRect>

class QWidget;

// Framework types must keep default visibility so RTTI matches across DSOs.
#pragma GCC visibility push(default)
namespace spappframework {

// ---- enums (values observed in original plugins; names are guesses) -------
// addActivity(): type 1 -> setDefaultActivity (the home shown at boot / runDefaultActivty),
// type 2 -> setMainActivity. Verified by disassembly of ActivityManagerImpl::addActivity.
enum ACTVITY_TYPE        { ACTIVITY_TYPE_NORMAL = 0, ACTIVITY_TYPE_DEFAULT = 1, ACTIVITY_TYPE_MAIN = 2 };
enum TRIGGER_PRIORITY    { TRIGGER_PRIORITY_DEFAULT = 4 };
enum AnmType             { ANM_NONE = 0 };
enum ACTVITY_RESUME_TYPE { RESUME_NONE = 0, RESUME_DEFAULT = 1 };
enum ACTIVITY_INFO_TYPE  { ACTIVITY_INFO_DEFAULT = 0 };
enum PRESENT_PERIOD      { PRESENT_PERIOD_DEFAULT = 0 };
enum UIHerarchy          { UI_HERARCHY_TOP = 0, UI_HERARCHY_APP = 1 };   // 1 = activities; 0 = above them (stock ReverseView)

class ActivityEventCbk;   // opaque, plugins pass a null pointer
struct ActivityInfo_;     // opaque

// ---- ActivityDispInfo / ActivityProperty (sizeof == 40) --------------------
// +0 vptr | +4 QString name | +8 QStringList icons | +12 type
// +16 QSharedPointer<ActivityEventCbk> cbk | +24 prio | +28 anm | +32 resume
// +36 QWidget* uiObj
class ActivityDispInfo {
public:
    ActivityDispInfo(const QString &name, QStringList &icons);
    virtual ~ActivityDispInfo();
    virtual QString getDispString() const = 0;       // label on home screen (usually tr(name))
    // ABI-critical: the real framework returns a QSharedPointer<QStringList>, not a
    // QStringList. The mangled name is identical (return type isn't mangled), so a
    // plain-QStringList override links fine but hands the framework a bogus shared
    // pointer (garbage refcount) -> crash in addActivity()/QVariant. Verified against
    // AuxinProperty::getDependModules in the v2 firmware.
    virtual QSharedPointer<QStringList> getDependModules() const = 0;  // module names, e.g. "auxin"

    QString getName() const;
    QStringList getDispIcon() const;
private:
    QString m_name;
    QStringList m_icons;
};

class ActivityProperty : public ActivityDispInfo {
public:
    ActivityProperty(const QString &name, ACTVITY_TYPE type,
                     QSharedPointer<ActivityEventCbk> cbk, QStringList &icons,
                     TRIGGER_PRIORITY prio, AnmType anm, ACTVITY_RESUME_TYPE resume);
    virtual ~ActivityProperty();

    virtual void setUiObj(QWidget *w);
    virtual QWidget *getUiObj();
    virtual void setPriority(TRIGGER_PRIORITY p);
    virtual TRIGGER_PRIORITY getPriority();
    virtual AnmType getAnmType();
    virtual bool needPowerResume();
    virtual QSharedPointer<ActivityEventCbk> getCbk();
    virtual QVariant getActivitySpecialInfo(ACTIVITY_INFO_TYPE t);

    ACTVITY_TYPE getActivityType();
private:
    int m_type;
    QSharedPointer<ActivityEventCbk> m_cbk;
    int m_prio, m_anm, m_resume;
    QWidget *m_ui;
};

// ---- Activity: interface implemented by every plugin -----------------------
// Plugin class = QObject + Activity, Q_INTERFACES(spappframework::Activity),
// IID "activity/0.1". Lifecycle methods return 0 on success.
class Activity {
public:
    virtual ~Activity() {}
    virtual int onCreat() = 0;      // create the UI (parent: UIManager::getUIHerarchy(1)), setUiObj(), show()
    virtual int onDestory() = 0;    // delete getUiObj()
    virtual int onStart() = 0;
    virtual int onStop() = 0;
    virtual QSharedPointer<ActivityProperty> getProperty() = 0;
};

// ---- ModuleManager (libappframework, implemented by ModuleManagerImpl) -----
// Only the static accessor is declared; the virtuals are reached by vtable index (from the address point),
// as the stock HomeLauncher::connectCbkToModule does (disassembled, v2.0.34):
//   [12] ModuleManagerImpl::getModule(QString const&) -> QSharedPointer<module plugin>
//   module plugin [16] getModuleObj() -> QObject* (e.g. InfoModule: signals restartHome(), refreshHomeSig())
class ModuleManager {
public:
    static QSharedPointer<ModuleManager> self();
};

// ---- ActivityManager (interface, implemented by ActivityManagerImpl) -------
class ActivityManager {
public:
    static QSharedPointer<ActivityManager> self();
    virtual ~ActivityManager();
    virtual int start(const QString &name, PRESENT_PERIOD period);
    virtual int stop(const QString &name);
    virtual int initObject(QObject *o);
    virtual int loadActivityInstances(const QString &dir);
    virtual int loadActivityInstance(const QString &path);
    virtual int enableActivity(QString &name, bool en);
    virtual int disableActivity(QString &name, bool dis);
    virtual int runActivity(bool b);
    virtual int startRunDefaultTimer(int ms);
    virtual int readActivityInfo(QList<ActivityInfo_> &out);
    virtual int enableDelayDestroy(bool b);
    virtual QString getCurrentActivityName();
    virtual int noifytActivityGetFocus();

    void runDefaultActivty();   // back to the default (home) activity
};

// ---- UIManager (static helpers) ---------------------------------------------
class UIManager {
public:
    static QWidget *getUIHerarchy(UIHerarchy level);
    static QRect getDeskTopRect();
    static QRect getMainAreaRect();
    static QRect getSystemBarRect();
    static QRect getSystemViewRect();
    static bool isRightDrive();
};

} // namespace spappframework
#pragma GCC visibility pop

Q_DECLARE_INTERFACE(spappframework::Activity, "activity/0.1")
