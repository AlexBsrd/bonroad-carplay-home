#pragma once
// Bring-up tracing to NVM (persistent, fsync'd). Remove before final.
void csTrace(const char *msg);       // append one line to trace.log
void csTracePhase(const char *msg);  // overwrite phase.log (for high-frequency paint steps)

// Paint timing: RAII per paintEvent, prints every ~2 s to stderr (the launcher log), e.g.
//   [perf] home: 24 frames/2s, avg 41.3 ms, max 67.0 ms
class ScopedPaint {
public:
    explicit ScopedPaint(const char *name);
    ~ScopedPaint();
private:
    const char *m_name;
    long long m_startNs;
};
