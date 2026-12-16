// Host stand-ins for the firmware APIs, so the UI code can be rendered on a PC.
#include <spappframework/activity.h>
#include <carscreen/fwapi.h>
#include <QObject>

namespace spappframework {
QSharedPointer<ActivityManager> ActivityManager::self() { return QSharedPointer<ActivityManager>(); }
QWidget *UIManager::getUIHerarchy(UIHerarchy) { return nullptr; }
QRect UIManager::getDeskTopRect() { return QRect(0, 0, 1920, 720); }
}

class FakeSetting : public QObject {
    Q_OBJECT
signals:
    void iLLLightStatus(bool);
    void carReverseStatus(bool);
    void reverseFrontRadarChanged(int, int, int, int);
    void reverseRearRadarChanged(int, int, int, int);
    void carRawDataSig(uchar *, int);
};

static FakeSetting *fake() { static FakeSetting f; return &f; }
bool Setting::getAccState() { return true; }
bool Setting::getPowerState() { return true; }
Setting *SettingProxy::getSettingInstance() { return reinterpret_cast<Setting *>(fake()); }
// car channel start-up (Vehicle::startCarChannel): no car on the PC
void Setting::initializeHcProtocol() { fprintf(stderr, "[stub] initializeHcProtocol\n"); }
void Setting::setDisplaySourceSwitch(int) {}
void Setting::setBMWIDrive(int) {}
void Setting::setBMWCCCCIC(int) {}
void Setting::setOemReverseExitDelayTime(int) {}
void Setting::setBlockNextPrevKey(bool) {}
QVariant DataSaveControl::readSettingData(const QString &, const QVariant &def, const QString &) { return def; }
QVariant DataDefault::getDefault(QString) { return QVariant(); }
QString SetupStrIdConst::BMWIDriverSettings, SetupStrIdConst::BMWIDriveA, SetupStrIdConst::BMWIDriveB,
    SetupStrIdConst::OriginalCarsScreenSettings, SetupStrIdConst::OriginalCarsBMW640X240, SetupStrIdConst::OriginalCarsBMW640X240_2,
    SetupStrIdConst::OriginalCarsBMW400X240, SetupStrIdConst::OriginalCarsBMW400X240_2, SetupStrIdConst::SetupCameraTypeSelection,
    SetupStrIdConst::SetupCameraTypeOriginalCamera, SetupStrIdConst::setupOemReverseExitDelayTime,
    SetupStrIdConst::setupUseCarsBluetoothChannel;
void emitLights(bool on) { emit fake()->iLLLightStatus(on); }

#include "stubs.moc"
