#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <cstdint>
#include <memory>
#include <vector>

class QQuickWindow;
class ControlProxy;

namespace mixxx {
namespace qml {

/// Frame timing diagnostics for a QQuickWindow, written to logcat once per second.
///
/// Why it exists: on a phone the waveform stuttered although the average frame rate looked
/// fine, and the usual tools (screen recordings, `dumpsys`) only see what the system composited,
/// not how each frame was produced. The probe timestamps the Qt Quick frame stages:
///
///     beforeSynchronizing -> afterSynchronizing   sync   (QML + updatePaintNode, the waveform's
///                                                          own per-frame work)
///     beforeRendering -> afterRendering            render (building and submitting the GL work)
///     afterRendering -> afterFrameEnd              post   (eglSwapBuffers; blocks on the display)
///     afterFrameEnd -> next beforeSynchronizing    idle   (the thread is free)
///
/// and the time between two finished frames (`interval`), which is what the eye sees. Intervals
/// are also bucketed in whole display refreshes ("refr{2:50 3:6 ...}"), because a steady
/// waveform draws every N-th refresh and anything else is a stutter.
///
/// It is off by default and costs a few timestamps per frame. Switch it on per run, without
/// rebuilding:
///
///     adb shell setprop debug.mixxx.frameprobe 1    (read every second; 0 switches it off)
///     adb logcat -s wfprobe
///
/// Output (one line per second):
///
///     fps=59.8 hz=120.0/120.0 int=16.7/25.0/41.7 refr{1:0 2:51 3:7 4:1 5+:0} sync=0.9/3.2
///     render=4.1/9.8 post=7.9/18.0 idle=3.0 busy=64%
///
///   hz        refresh rate as Qt sees it / as Android reports it (they can differ: HyperOS
///             changes the panel rate at runtime)
///   int       frame interval p50/p95/max in ms
///   sync...   average/max in ms
///   busy      share of the second the render thread spent in sync + render + post
///   wf        frames that contained a waveform / waveform paints / frames without one
///   audio     usage: share of the audio callback period spent in the engine (near 100% means
///             crackles); uf: every audio underflow in that second; ov: those Mixxx reported
///             (at most one per 500 ms); at: which places in the code saw an underflow
///             (bit N = SoundManager::underflowHappened(N))
class FrameProbe : public QObject {
    Q_OBJECT
  public:
    explicit FrameProbe(QObject* parent = nullptr);

    /// Starts watching `pWindow` (idempotent; a window can be replaced at runtime).
    void attach(QQuickWindow* pWindow);

    /// Called by every waveform item each time it is painted (updatePaintNode). Lets the probe
    /// tell frames that contain a waveform from frames caused by something else (animations,
    /// VU meters, text...): if the window renders more often than the waveforms ask for, the
    /// difference comes from the other items.
    static void noteWaveformPaint();

  private:
    struct Stats {
        std::vector<double> intervalsMs;
        double syncSum{0};
        double syncMax{0};
        double renderSum{0};
        double renderMax{0};
        double postSum{0};
        double postMax{0};
        double idleSum{0};
        std::int64_t busyMicros{0};
        int frames{0};
        int framesWithWaveform{0};
        int waveformPaints{0};
        void clear();
    };

    static std::int64_t nowMicros();
    void onBeforeSynchronizing();
    void onAfterSynchronizing();
    void onBeforeRendering();
    void onAfterRendering();
    void onAfterFrameEnd();
    void flush(std::int64_t nowUs);

    QQuickWindow* m_pWindow{nullptr};
    bool m_enabled{false};
    QElapsedTimer m_propertyCheck;

    std::int64_t m_syncBegin{0};
    std::int64_t m_syncEnd{0};
    std::int64_t m_renderBegin{0};
    std::int64_t m_renderEnd{0};
    std::int64_t m_prevFrameEnd{0};
    std::int64_t m_windowStart{0};

    Stats m_stats;

    // Audio engine health, shown next to the frame timing: a late audio engine and a slow
    // render thread are usually the same problem seen from two sides.
    std::unique_ptr<ControlProxy> m_pAudioUsage;
    std::unique_ptr<ControlProxy> m_pAudioOverloadCount;
    unsigned m_lastUnderflowTotal{0};
    double m_lastOverloadCount{0};
};

} // namespace qml
} // namespace mixxx
