#include "qml/frameprobe.h"

#include <QQuickWindow>
#include <QScreen>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>

#ifdef Q_OS_ANDROID
#include <android/log.h>
#include <sys/system_properties.h>

#include <QJniEnvironment>
#include <QJniObject>
#include <QtCore/private/qandroidextras_p.h>
#endif

#include "control/controlproxy.h"
#include "moc_frameprobe.cpp"
#include "soundio/soundmanager.h"

namespace mixxx {
namespace qml {

namespace {

constexpr std::int64_t kReportEveryMicros = 1'000'000;

// Waveform items painted since the last finished frame (any thread may write).
std::atomic<int> s_waveformPaintsThisFrame{0};
constexpr int kPropertyCheckEveryMs = 1000;

#ifdef Q_OS_ANDROID
bool probeRequested() {
    char value[PROP_VALUE_MAX] = {0};
    __system_property_get("debug.mixxx.frameprobe", value);
    return value[0] == '1';
}

/// Refresh rate according to Android (Display.getRefreshRate), 0 when unavailable.
float androidRefreshHz() {
    QJniObject context = QNativeInterface::QAndroidApplication::context();
    if (!context.isValid()) {
        return 0.f;
    }
    QJniObject display = context.callObjectMethod("getDisplay", "()Landroid/view/Display;");
    float hz = 0.f;
    if (display.isValid()) {
        hz = display.callMethod<jfloat>("getRefreshRate");
    }
    QJniEnvironment().checkAndClearExceptions();
    return hz;
}
#endif

double percentile(std::vector<double>* pSorted, double p) {
    if (pSorted->empty()) {
        return 0.0;
    }
    const std::size_t index = std::min(pSorted->size() - 1,
            static_cast<std::size_t>(p * static_cast<double>(pSorted->size())));
    return (*pSorted)[index];
}

} // namespace

void FrameProbe::noteWaveformPaint() {
    s_waveformPaintsThisFrame.fetch_add(1, std::memory_order_relaxed);
}

void FrameProbe::Stats::clear() {
    *this = Stats();
}

FrameProbe::FrameProbe(QObject* parent)
        : QObject(parent),
          m_pAudioUsage(std::make_unique<ControlProxy>(
                  QStringLiteral("[App]"), QStringLiteral("audio_latency_usage"))),
          m_pAudioOverloadCount(std::make_unique<ControlProxy>(
                  QStringLiteral("[App]"), QStringLiteral("audio_latency_overload_count"))) {
    m_propertyCheck.start();
}

std::int64_t FrameProbe::nowMicros() {
    return std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now().time_since_epoch())
            .count();
}

void FrameProbe::attach(QQuickWindow* pWindow) {
    if (!pWindow || pWindow == m_pWindow) {
        return;
    }
    m_pWindow = pWindow;
    // Direct connections: the signals must be handled on the thread that emits them, at the
    // moment they are emitted, or the timestamps are meaningless.
    connect(pWindow,
            &QQuickWindow::beforeSynchronizing,
            this,
            &FrameProbe::onBeforeSynchronizing,
            Qt::DirectConnection);
    connect(pWindow,
            &QQuickWindow::afterSynchronizing,
            this,
            &FrameProbe::onAfterSynchronizing,
            Qt::DirectConnection);
    connect(pWindow,
            &QQuickWindow::beforeRendering,
            this,
            &FrameProbe::onBeforeRendering,
            Qt::DirectConnection);
    connect(pWindow,
            &QQuickWindow::afterRendering,
            this,
            &FrameProbe::onAfterRendering,
            Qt::DirectConnection);
    connect(pWindow,
            &QQuickWindow::afterFrameEnd,
            this,
            &FrameProbe::onAfterFrameEnd,
            Qt::DirectConnection);
}

void FrameProbe::onBeforeSynchronizing() {
    if (m_enabled) {
        m_syncBegin = nowMicros();
    }
}

void FrameProbe::onAfterSynchronizing() {
    if (m_enabled) {
        m_syncEnd = nowMicros();
    }
}

void FrameProbe::onBeforeRendering() {
    if (m_enabled) {
        m_renderBegin = nowMicros();
    }
}

void FrameProbe::onAfterRendering() {
    if (m_enabled) {
        m_renderEnd = nowMicros();
    }
}

void FrameProbe::onAfterFrameEnd() {
#ifdef Q_OS_ANDROID
    if (m_propertyCheck.elapsed() >= kPropertyCheckEveryMs) {
        m_propertyCheck.restart();
        const bool requested = probeRequested();
        if (requested != m_enabled) {
            m_enabled = requested;
            m_stats.clear();
            m_prevFrameEnd = 0;
            m_windowStart = 0;
            if (m_enabled) {
                __android_log_print(ANDROID_LOG_INFO, "wfprobe", "frame probe on");
            }
        }
    }
#endif
    if (!m_enabled) {
        return;
    }

    const std::int64_t end = nowMicros();
    if (m_windowStart == 0) {
        m_windowStart = end;
    }
    // A frame that skipped a stage (e.g. nothing to render) leaves stale stamps: ignore it.
    const bool complete = m_syncBegin > 0 && m_syncEnd >= m_syncBegin &&
            m_renderBegin >= m_syncEnd && m_renderEnd >= m_renderBegin && end >= m_renderEnd;
    if (complete) {
        const double syncMs = static_cast<double>(m_syncEnd - m_syncBegin) / 1000.0;
        const double renderMs = static_cast<double>(m_renderEnd - m_renderBegin) / 1000.0;
        const double postMs = static_cast<double>(end - m_renderEnd) / 1000.0;
        m_stats.syncSum += syncMs;
        m_stats.syncMax = std::max(m_stats.syncMax, syncMs);
        m_stats.renderSum += renderMs;
        m_stats.renderMax = std::max(m_stats.renderMax, renderMs);
        m_stats.postSum += postMs;
        m_stats.postMax = std::max(m_stats.postMax, postMs);
        m_stats.busyMicros += end - m_syncBegin;
        if (m_prevFrameEnd > 0) {
            m_stats.intervalsMs.push_back(static_cast<double>(end - m_prevFrameEnd) / 1000.0);
            m_stats.idleSum += static_cast<double>(m_syncBegin - m_prevFrameEnd) / 1000.0;
        }
        ++m_stats.frames;
        const int paints = s_waveformPaintsThisFrame.load(std::memory_order_relaxed);
        if (paints > 0) {
            ++m_stats.framesWithWaveform;
            m_stats.waveformPaints += paints;
        }
    }
    s_waveformPaintsThisFrame.store(0, std::memory_order_relaxed);
    m_prevFrameEnd = end;
    m_syncBegin = m_syncEnd = m_renderBegin = m_renderEnd = 0;

    if (end - m_windowStart >= kReportEveryMicros) {
        flush(end);
    }
}

void FrameProbe::flush(std::int64_t nowUs) {
    const double windowSecs = static_cast<double>(nowUs - m_windowStart) / 1e6;
    const int frames = m_stats.frames;
    if (frames > 0 && windowSecs > 0) {
        double qtHz = 0;
        if (m_pWindow && m_pWindow->screen()) {
            qtHz = m_pWindow->screen()->refreshRate();
        }
        double osHz = 0;
#ifdef Q_OS_ANDROID
        osHz = androidRefreshHz();
#endif
        // Whole display refreshes between two frames. Use the rate Android reports (what the
        // panel really does) and fall back to Qt's.
        const double refreshHz = osHz > 1.0 ? osHz : (qtHz > 1.0 ? qtHz : 60.0);
        const double refreshMs = 1000.0 / refreshHz;
        int buckets[6] = {0, 0, 0, 0, 0, 0}; // <1, 1, 2, 3, 4, 5+ refreshes
        for (double iv : m_stats.intervalsMs) {
            const double n = iv / refreshMs;
            const int b = n < 0.75 ? 0 : static_cast<int>(std::min(5.0, std::round(n)));
            ++buckets[b];
        }
        std::vector<double> sorted = m_stats.intervalsMs;
        std::sort(sorted.begin(), sorted.end());
        const double count = static_cast<double>(frames);
        const double busyPct = 100.0 * static_cast<double>(m_stats.busyMicros) /
                (windowSecs * 1e6);
        const double audioUsage = m_pAudioUsage ? m_pAudioUsage->get() : 0.0;
        SoundManager::UnderflowStats& underflows = SoundManager::underflowStats();
        const unsigned underflowTotal = underflows.total.load(std::memory_order_relaxed);
        const unsigned underflowsNow = underflowTotal - m_lastUnderflowTotal;
        m_lastUnderflowTotal = underflowTotal;
        const unsigned underflowSites = underflows.codeMask.exchange(0, std::memory_order_relaxed);
        const double overloadTotal = m_pAudioOverloadCount ? m_pAudioOverloadCount->get() : 0.0;
        const double overloadsNow = overloadTotal - m_lastOverloadCount;
        m_lastOverloadCount = overloadTotal;
        const double idleAvg = m_stats.intervalsMs.empty()
                ? 0.0
                : m_stats.idleSum / static_cast<double>(m_stats.intervalsMs.size());
#ifdef Q_OS_ANDROID
        __android_log_print(ANDROID_LOG_INFO,
                "wfprobe",
                "fps=%.1f hz=%.1f/%.1f int=%.1f/%.1f/%.1f refr{<1:%d 1:%d 2:%d 3:%d 4:%d 5+:%d} "
                "sync=%.1f/%.1f render=%.1f/%.1f post=%.1f/%.1f idle=%.1f busy=%.0f%% "
                "wf{frames=%d paints=%d other=%d} audio{usage=%.0f%% uf=%u ov=%.0f at=0x%x}",
                count / windowSecs,
                qtHz,
                osHz,
                percentile(&sorted, 0.5),
                percentile(&sorted, 0.95),
                sorted.empty() ? 0.0 : sorted.back(),
                buckets[0],
                buckets[1],
                buckets[2],
                buckets[3],
                buckets[4],
                buckets[5],
                m_stats.syncSum / count,
                m_stats.syncMax,
                m_stats.renderSum / count,
                m_stats.renderMax,
                m_stats.postSum / count,
                m_stats.postMax,
                idleAvg,
                busyPct,
                m_stats.framesWithWaveform,
                m_stats.waveformPaints,
                frames - m_stats.framesWithWaveform,
                audioUsage * 100.0,
                underflowsNow,
                overloadsNow,
                underflowSites);
#else
        Q_UNUSED(buckets);
        Q_UNUSED(busyPct);
        Q_UNUSED(idleAvg);
        Q_UNUSED(audioUsage);
        Q_UNUSED(underflowsNow);
        Q_UNUSED(overloadsNow);
        Q_UNUSED(underflowSites);
#endif
    }
    m_stats.clear();
    m_windowStart = nowUs;
}

} // namespace qml
} // namespace mixxx
