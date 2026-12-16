// Raw frames of the CAN box (W-CCC/CIC, RZC protocol on /dev/ttyS1), read in-process.
// The firmware's reader (libappmcucommunication, rzc_can_serial_read) decodes almost nothing for
// BMW and drops the rest; we redirect its open/read/close (GOT entries) to wrappers that copy
// every byte it reads from the port to our parser. Nothing is changed in what the firmware gets.
// Frame: 2e CMD LEN DATA[LEN] CHK, CHK = 0xff - (CMD + LEN + sum(DATA)). See ETAT_DU_PROJET.
#pragma once
#include <QByteArray>
#include <QObject>

class CanBox : public QObject {
    Q_OBJECT
public:
    static CanBox *instance();
    // Patch libappmcucommunication's GOT. Call before Setting::initializeHcProtocol().
    // Returns the number of entries patched (5 expected: open, open64, read, write, close).
    static int install();
    // Parser input (bytes in stream order, any chunking). Thread-safe enough for one reader.
    void feed(const unsigned char *data, int len);
    int frames() const { return m_frames; }

signals:
    // emitted from the reader thread: connect with the default (queued) connection type
    void frame(int cmd, const QByteArray &data);

private:
    CanBox() {}
    unsigned char m_buf[260];
    int m_len = 0;
    int m_frames = 0;
};
