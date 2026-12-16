// Minimal declarations of firmware classes used by carscreen plugins.
// Reverse-engineered from libappmcucommunication.so (firmware v3.0.7), see docs/reverse.md.
// Only non-virtual members and static accessors are declared, so no vtable layout is assumed.
#pragma once

class QObject;
class QString;
class QVariant;

#pragma GCC visibility push(default)

// Vehicle / MCU settings singleton. It is a QObject (at offset 0) whose signals
// are reached through QObject::connect(SIGNAL(...)) on the pointer cast to QObject*.
class Setting {
public:
    bool getAccState();     // ignition (ACC) on
    bool getPowerState();
    // Car channel start-up, done by the stock home (HomeView::activityPluginReadySlot, v2 + v3):
    // opens the CAN box UART (/dev/ttyS1, radars, reverse...) then applies the BMW settings.
    void initializeHcProtocol();
    void setDisplaySourceSwitch(int);
    void setBMWIDrive(int);
    void setBMWCCCCIC(int);
    void setOemReverseExitDelayTime(int);
    void setBlockNextPrevKey(bool);
};

// Setup database (libsysset). Both are static: r0 = returned QVariant, r1.. = arguments.
class DataSaveControl {
public:
    static QVariant readSettingData(const QString &key, const QVariant &def, const QString &group);
};
class DataDefault {
public:
    static QVariant getDefault(QString key);
};
// Setting keys and values (QString constants in libsysset)
class SetupStrIdConst {
public:
    static QString BMWIDriverSettings, BMWIDriveA, BMWIDriveB;
    static QString OriginalCarsScreenSettings, OriginalCarsBMW640X240, OriginalCarsBMW640X240_2,
                   OriginalCarsBMW400X240, OriginalCarsBMW400X240_2;
    static QString SetupCameraTypeSelection, SetupCameraTypeOriginalCamera, setupOemReverseExitDelayTime;
    static QString setupUseCarsBluetoothChannel;
};

class SettingProxy {
public:
    static Setting *getSettingInstance();
};

#pragma GCC visibility pop

inline QObject *settingObject() {
    return reinterpret_cast<QObject *>(SettingProxy::getSettingInstance());
}
