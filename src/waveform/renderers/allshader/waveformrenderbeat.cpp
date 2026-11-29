#include "waveform/renderers/allshader/waveformrenderbeat.h"

#include <QDomNode>
#include <algorithm>

#include "control/controlproxy.h"
#include "engine/engine.h"
#include "moc_waveformrenderbeat.cpp"
#include "rendergraph/geometry.h"
#include "rendergraph/material/unicolormaterial.h"
#include "rendergraph/vertexupdaters/vertexupdater.h"
#include "skin/legacy/skincontext.h"
#include "track/beatutils.h"
#include "track/track.h"
#include "waveform/renderers/waveformwidgetrenderer.h"
#include "waveform/waveform.h"
#include "waveform/waveformwidgetfactory.h"
#include "widget/wskincolor.h"

using namespace rendergraph;

namespace {
constexpr int kBeatsPerBar = 4;
constexpr float kBarLineWidth = 3.f;
// yellow: red is the bass in the RGB waveform
const QColor kBarColor(0xFF, 0xD6, 0x00);
const QColor kKickColor(0xFF, 0xFF, 0xFF, 0xE6);
constexpr double kKickMinDistanceSecs = 0.35;
constexpr float kKickLocalMaxFraction = 0.6f;
constexpr double kKickLevelWindowSecs = 0.15;
constexpr float kKickMinLevel = 0.45f;
constexpr float kKickStemHeight = 10.f;
constexpr float kKickStemWidth = 2.f;
constexpr float kKickCapWidth = 9.f;
constexpr float kKickCapHeight = 3.f;
const QColor kNumberBoxColor(0, 0, 0, 0xD0);
const QColor kNumberColor(0xFF, 0xFF, 0xFF);
const QColor kFirstNumberColor(0xFF, 0xD6, 0x00);
constexpr float kDigitWidth = 9.f;
constexpr float kDigitHeight = 16.f;
constexpr float kDigitStroke = 2.5f;
constexpr float kDigitPadding = 3.f;

// The segments of a seven segment display, as bits
enum Segment {
    kTop = 1,
    kTopRight = 2,
    kBottomRight = 4,
    kBottom = 8,
    kBottomLeft = 16,
    kTopLeft = 32,
    kMiddle = 64,
};
// digits 1 to 4
constexpr int kDigits[kBeatsPerBar] = {
        kTopRight | kBottomRight,
        kTop | kTopRight | kMiddle | kBottomLeft | kBottom,
        kTop | kTopRight | kMiddle | kBottomRight | kBottom,
        kTopLeft | kMiddle | kTopRight | kBottomRight,
};

int segmentCount(int digit) {
    int count = 0;
    for (int bits = kDigits[digit - 1]; bits != 0; bits >>= 1) {
        count += bits & 1;
    }
    return count;
}

void addDigit(VertexUpdater* pUpdater, int digit, float x, float y) {
    const int segments = kDigits[digit - 1];
    const float right = x + kDigitWidth;
    const float middle = y + kDigitHeight / 2;
    const float bottom = y + kDigitHeight;
    const float half = kDigitStroke / 2;
    if (segments & kTop) {
        pUpdater->addRectangle({x, y}, {right, y + kDigitStroke});
    }
    if (segments & kTopRight) {
        pUpdater->addRectangle({right - kDigitStroke, y}, {right, middle});
    }
    if (segments & kBottomRight) {
        pUpdater->addRectangle({right - kDigitStroke, middle}, {right, bottom});
    }
    if (segments & kBottom) {
        pUpdater->addRectangle({x, bottom - kDigitStroke}, {right, bottom});
    }
    if (segments & kBottomLeft) {
        pUpdater->addRectangle({x, middle}, {x + kDigitStroke, bottom});
    }
    if (segments & kTopLeft) {
        pUpdater->addRectangle({x, y}, {x + kDigitStroke, middle});
    }
    if (segments & kMiddle) {
        pUpdater->addRectangle({x, middle - half}, {right, middle + half});
    }
}
} // namespace

namespace allshader {

WaveformRenderBeat::WaveformRenderBeat(WaveformWidgetRenderer* waveformWidget,
        ::WaveformRendererAbstract::PositionSource type)
        : ::WaveformRendererAbstract(waveformWidget),
          m_isSlipRenderer(type == ::WaveformRendererAbstract::Slip) {
    initForRectangles<UniColorMaterial>(0);
    setUsePreprocess(true);

    // Bar lines (every kBeatsPerBar-th beat) are drawn by a child node so they
    // can have their own color.
    auto pBarNode = std::make_unique<GeometryNode>();
    m_pBarNode = pBarNode.get();
    m_pBarNode->initForRectangles<UniColorMaterial>(0);
    appendChildNode(std::move(pBarNode));

    // Kick marks, only for the main renderer
    auto pKickNode = std::make_unique<GeometryNode>();
    m_pKickNode = pKickNode.get();
    m_pKickNode->initForRectangles<UniColorMaterial>(0);
    appendChildNode(std::move(pKickNode));

    // in this order: the digits are drawn over their boxes
    for (auto* ppNode : {&m_pNumberBoxNode, &m_pNumberNode, &m_pFirstNumberNode}) {
        auto pNode = std::make_unique<GeometryNode>();
        *ppNode = pNode.get();
        pNode->initForRectangles<UniColorMaterial>(0);
        appendChildNode(std::move(pNode));
    }
}

void WaveformRenderBeat::setup(const QDomNode& node, const SkinContext& skinContext) {
    m_color = QColor(skinContext.selectString(node, QStringLiteral("BeatColor")));
    m_color = WSkinColor::getCorrectColor(m_color).toRgb();
}

void WaveformRenderBeat::draw(QPainter* painter, QPaintEvent* event) {
    Q_UNUSED(painter);
    Q_UNUSED(event);
    DEBUG_ASSERT(false);
}

void WaveformRenderBeat::preprocess() {
    if (!preprocessInner()) {
        geometry().allocate(0);
        markDirtyGeometry();
        m_pBarNode->geometry().allocate(0);
        m_pBarNode->markDirtyGeometry();
        m_pKickNode->geometry().allocate(0);
        m_pKickNode->markDirtyGeometry();
        clearNumbers();
    }
}

double WaveformRenderBeat::previewFrames() {
    if (!m_editorControlsResolved && !m_waveformRenderer->getGroup().isEmpty()) {
        m_editorControlsResolved = true;
        // only the first two decks have them
        m_pShowNumbers = std::make_unique<ControlProxy>(m_waveformRenderer->getGroup(),
                QStringLiteral("beatedit_numbers"),
                nullptr,
                ControlFlag::AllowMissingOrInvalid);
        m_pPreview = std::make_unique<ControlProxy>(m_waveformRenderer->getGroup(),
                QStringLiteral("beatedit_preview"),
                nullptr,
                ControlFlag::AllowMissingOrInvalid);
    }
    return m_pPreview && m_pPreview->valid() ? m_pPreview->get() : 0.0;
}

void WaveformRenderBeat::clearNumbers() {
    for (auto* pNode : {m_pNumberBoxNode, m_pNumberNode, m_pFirstNumberNode}) {
        pNode->geometry().allocate(0);
        pNode->markDirtyGeometry();
    }
}

void WaveformRenderBeat::updateNumberNodes(
        ::WaveformRendererAbstract::PositionSource positionType,
        mixxx::audio::FramePos startPosition,
        mixxx::audio::FramePos endPosition,
        double previewOffset,
        float devicePixelRatio) {
    if (m_isSlipRenderer || !m_pShowNumbers || !m_pShowNumbers->valid() ||
            !m_pShowNumbers->toBool()) {
        clearNumbers();
        return;
    }
    const mixxx::BeatsPointer pBeats = m_waveformRenderer->getTrackInfo()->getBeats();
    const auto firstBeat = pBeats->cfirstmarker();
    const int barOffset = m_waveformRenderer->getBarOffset();
    // 1 to 4, the 1 on the bar lines
    const auto numberOf = [&firstBeat, barOffset](const mixxx::Beats::ConstIterator& it) {
        const int beatIndex = it - firstBeat - barOffset;
        return ((beatIndex % kBeatsPerBar) + kBeatsPerBar) % kBeatsPerBar + 1;
    };
    const auto first = pBeats->iteratorFrom(startPosition);

    int boxes = 0;
    int whiteRects = 0;
    int redRects = 0;
    for (auto it = first; it != pBeats->cend() && *it <= endPosition; ++it) {
        const int number = numberOf(it);
        ++boxes;
        (number == 1 ? redRects : whiteRects) += segmentCount(number);
    }
    const int numVerticesPerRect = 6;
    m_pNumberBoxNode->geometry().allocate(boxes * numVerticesPerRect);
    m_pNumberNode->geometry().allocate(whiteRects * numVerticesPerRect);
    m_pFirstNumberNode->geometry().allocate(redRects * numVerticesPerRect);
    VertexUpdater boxUpdater{m_pNumberBoxNode->geometry().vertexDataAs<Geometry::Point2D>()};
    VertexUpdater whiteUpdater{m_pNumberNode->geometry().vertexDataAs<Geometry::Point2D>()};
    VertexUpdater redUpdater{
            m_pFirstNumberNode->geometry().vertexDataAs<Geometry::Point2D>()};

    // at the bottom: the kick marks are at the top
    const float boxHeight = kDigitHeight + 2 * kDigitPadding;
    const float top = m_waveformRenderer->getBreadth() - boxHeight - 2.f;
    for (auto it = first; it != pBeats->cend() && *it <= endPosition; ++it) {
        double x = m_waveformRenderer->transformSamplePositionInRendererWorld(
                (it->value() + previewOffset) * mixxx::kEngineChannelOutputCount,
                positionType);
        x = qRound(x * devicePixelRatio) / devicePixelRatio;
        // right of the beat line, so that the line stays visible
        const float left = static_cast<float>(x) + 3.f;
        boxUpdater.addRectangle({left, top},
                {left + kDigitWidth + 2 * kDigitPadding, top + boxHeight});
        const int number = numberOf(it);
        addDigit(number == 1 ? &redUpdater : &whiteUpdater,
                number,
                left + kDigitPadding,
                top + kDigitPadding);
    }
    const std::pair<GeometryNode*, QColor> nodes[] = {
            {m_pNumberBoxNode, kNumberBoxColor},
            {m_pNumberNode, kNumberColor},
            {m_pFirstNumberNode, kFirstNumberColor}};
    for (const auto& [pNode, color] : nodes) {
        pNode->markDirtyGeometry();
        pNode->material().setUniform(1, color);
        pNode->markDirtyMaterial();
    }
}

bool WaveformRenderBeat::preprocessInner() {
    const TrackPointer trackInfo = m_waveformRenderer->getTrackInfo();

    if (!trackInfo || (m_isSlipRenderer && !m_waveformRenderer->isSlipActive())) {
        return false;
    }

    const bool isStemTrack = trackInfo && trackInfo->hasStem() &&
            trackInfo->getWaveform() && trackInfo->getWaveform()->hasStem();
    const bool splitStemTracks = isStemTrack && WaveformWidgetFactory::isCreated() &&
            WaveformWidgetFactory::instance()->isStemSplitTracks();

    auto positionType = m_isSlipRenderer ? ::WaveformRendererAbstract::Slip
                                         : ::WaveformRendererAbstract::Play;

    mixxx::BeatsPointer trackBeats = trackInfo->getBeats();
    if (!trackBeats) {
        return false;
    }

#ifndef __SCENEGRAPH__
    int alpha = m_waveformRenderer->getBeatGridAlpha();
    if (alpha == 0) {
        return false;
    }
    m_color.setAlphaF(alpha / 100.0f);
#endif

    if (!m_color.alpha()) {
        // Don't render the beatgrid lines is there are fully transparent
        return false;
    }

    const float devicePixelRatio = m_waveformRenderer->getDevicePixelRatio();

    const double trackSamples = m_waveformRenderer->getTrackSamples();
    if (trackSamples <= 0.0) {
        return false;
    }

    const double firstDisplayedPosition =
            m_waveformRenderer->getFirstDisplayedPosition(positionType);
    const double lastDisplayedPosition =
            m_waveformRenderer->getLastDisplayedPosition(positionType);

    const auto startPosition = mixxx::audio::FramePos::fromEngineSamplePos(
            firstDisplayedPosition * trackSamples);
    const auto endPosition = mixxx::audio::FramePos::fromEngineSamplePos(
            lastDisplayedPosition * trackSamples);

    if (!startPosition.isValid() || !endPosition.isValid()) {
        return false;
    }

    const float rendererBreadth = m_waveformRenderer->getBreadth();

    // while the grid is dragged in the beat grid editor, its lines are drawn this far
    // away; the beats that will be visible there are the ones this far back
    const double previewOffset = previewFrames();
    const mixxx::audio::FramePos gridStart = startPosition - previewOffset;
    const mixxx::audio::FramePos gridEnd = endPosition - previewOffset;

    const int numVerticesPerLine = 6; // 2 triangles

    // Count the number of beats in the range to reserve space in the m_vertices vector.
    // Note that we could also use
    //   int numBearsInRange = trackBeats->numBeatsInRange(startPosition, endPosition);
    // for this, but there have been reports of that method failing with a DEBUG_ASSERT.
    // Mixxx has no downbeat information, so bars are counted from the first
    // beat of the grid. Every kBeatsPerBar-th beat is drawn as a bar line,
    // like the bar markers in Rekordbox.
    const auto firstBeat = trackBeats->cfirstmarker();
    const int barOffset = m_waveformRenderer->getBarOffset();
    const auto isBarStart = [&firstBeat, barOffset](const mixxx::Beats::ConstIterator& it) {
        const int beatIndex = it - firstBeat - barOffset;
        return ((beatIndex % kBeatsPerBar) + kBeatsPerBar) % kBeatsPerBar == 0;
    };

    int numBeatsInRange = 0;
    int numBarsInRange = 0;
    for (auto it = trackBeats->iteratorFrom(gridStart);
            it != trackBeats->cend() && *it <= gridEnd;
            ++it) {
        if (isBarStart(it)) {
            numBarsInRange++;
        } else {
            numBeatsInRange++;
        }
    }

    const int numBoxesPerBeat = (m_isSlipRenderer && splitStemTracks)
            ? mixxx::kMaxSupportedStems
            : 1;
    const int reserved = numBeatsInRange * numVerticesPerLine * numBoxesPerBeat;
    geometry().allocate(reserved);

    VertexUpdater vertexUpdater{geometry().vertexDataAs<Geometry::Point2D>()};

    m_pBarNode->geometry().allocate(numBarsInRange * numVerticesPerLine * numBoxesPerBeat);
    VertexUpdater barVertexUpdater{
            m_pBarNode->geometry().vertexDataAs<Geometry::Point2D>()};

    const float boxBreadth = splitStemTracks
            ? rendererBreadth / static_cast<float>(mixxx::kMaxSupportedStems)
            : rendererBreadth;

    for (auto it = trackBeats->iteratorFrom(gridStart);
            it != trackBeats->cend() && *it <= gridEnd;
            ++it) {
        const bool barStart = isBarStart(it);
        const float lineWidth = barStart ? kBarLineWidth : 1.f;
        VertexUpdater& updater = barStart ? barVertexUpdater : vertexUpdater;

        double beatPosition =
                it->toEngineSamplePos() + previewOffset * mixxx::kEngineChannelOutputCount;
        double xBeatPoint =
                m_waveformRenderer->transformSamplePositionInRendererWorld(
                        beatPosition, positionType);

        xBeatPoint = qRound(xBeatPoint * devicePixelRatio) / devicePixelRatio;

        // Center the thicker bar line on the beat position
        const float x1 = static_cast<float>(xBeatPoint) - (lineWidth - 1.f) / 2.f;
        const float x2 = x1 + lineWidth;

        if (m_isSlipRenderer && splitStemTracks) {
            for (int stemIdx = 0; stemIdx < mixxx::kMaxSupportedStems; ++stemIdx) {
                const float posy1 = stemIdx * boxBreadth;
                const float posy2 = posy1 + boxBreadth / 2.f;
                updater.addRectangle({x1, posy1}, {x2, posy2});
            }
        } else {
            updater.addRectangle({x1, 0.f},
                    {x2, m_isSlipRenderer ? rendererBreadth / 2 : rendererBreadth});
        }
    }
    markDirtyGeometry();
    m_pBarNode->markDirtyGeometry();

    DEBUG_ASSERT(numBeatsInRange * numVerticesPerLine * numBoxesPerBeat ==
            vertexUpdater.index());
    DEBUG_ASSERT(numBarsInRange * numVerticesPerLine * numBoxesPerBeat ==
            barVertexUpdater.index());

    material().setUniform(1, m_color);
    markDirtyMaterial();

    QColor barColor = kBarColor;
    barColor.setAlphaF(m_color.alphaF());
    m_pBarNode->material().setUniform(1, barColor);
    m_pBarNode->markDirtyMaterial();

    updateKickNode(positionType, startPosition, endPosition, devicePixelRatio);
    updateNumberNodes(positionType, gridStart, gridEnd, previewOffset, devicePixelRatio);

    return true;
}

// Finds the kick onsets of the whole track once, from the low band of the waveform
void WaveformRenderBeat::updateKickOnsets(
        const ConstWaveformPointer& pWaveform, mixxx::audio::SampleRate sampleRate) {
    if (!pWaveform || pWaveform->getCompletion() < pWaveform->getDataSize() ||
            pWaveform->getDataSize() < 32 || pWaveform->getAudioVisualRatio() <= 0 ||
            !sampleRate.isValid()) {
        m_pKickWaveform.reset();
        m_kickWaveformSize = 0;
        m_kickFrames.clear();
        return;
    }
    if (pWaveform == m_pKickWaveform && pWaveform->getDataSize() == m_kickWaveformSize) {
        return; // already done
    }
    m_pKickWaveform = pWaveform;
    m_kickWaveformSize = pWaveform->getDataSize();
    m_kickFrames.clear();

    const double ratio = pWaveform->getAudioVisualRatio(); // frames per visual sample
    const int visualCount = pWaveform->getDataSize() / 2;  // interleaved stereo
    std::vector<float> envelope(visualCount);
    for (int i = 0; i < visualCount; ++i) {
        envelope[i] = static_cast<float>(
                std::max(pWaveform->getLow(2 * i), pWaveform->getLow(2 * i + 1)));
    }
    // Only strong, dominant low band hits are kicks: not the small fluctuations of
    // an intro or a breakdown, and not the bass notes between two kicks.
    const auto onsets = BeatUtils::detectOnsets(envelope,
            ratio,
            mixxx::audio::FramePos(0),
            sampleRate,
            kKickMinDistanceSecs,
            kKickLocalMaxFraction);
    std::vector<float> sorted(envelope);
    std::sort(sorted.begin(), sorted.end());
    const float p90 = sorted[static_cast<size_t>(0.9 * (sorted.size() - 1))];
    const int levelWindow = std::max(1, static_cast<int>(kKickLevelWindowSecs * sampleRate / ratio));
    m_kickFrames.reserve(onsets.size());
    for (const auto& onset : onsets) {
        const int from = static_cast<int>(onset.value() / ratio);
        const int to = std::min(visualCount, from + levelWindow);
        if (to <= from) {
            continue;
        }
        float sum = 0;
        for (int i = from; i < to; ++i) {
            sum += envelope[i];
        }
        // Level of the low band right after the hit, compared to the loud parts of the track
        if (sum / (to - from) >= kKickMinLevel * p90) {
            m_kickFrames.push_back(onset.value());
        }
    }
}

void WaveformRenderBeat::updateKickNode(::WaveformRendererAbstract::PositionSource positionType,
        mixxx::audio::FramePos startPosition,
        mixxx::audio::FramePos endPosition,
        float devicePixelRatio) {
    // Off by default. Turn it on in the skin settings ("Kick marks on waveform")
    // or with the environment variable MIXXX_KICK_MARKS=on. They are also shown while
    // the beat grid editor is open, to line the grid up with them
    static const bool kForcedOn = qEnvironmentVariable("MIXXX_KICK_MARKS") == QStringLiteral("on");
    if (!m_showKickMarksResolved) {
        m_showKickMarksResolved = true;
        m_pShowKickMarks = std::make_unique<ControlProxy>(
                QStringLiteral("[Skin]"), QStringLiteral("show_kick_marks"));
    }
    const bool editing = m_pShowNumbers && m_pShowNumbers->valid() && m_pShowNumbers->toBool();
    const bool enabled =
            kForcedOn || editing || (m_pShowKickMarks && m_pShowKickMarks->toBool());
    if (!enabled || m_isSlipRenderer) {
        m_pKickNode->geometry().allocate(0);
        m_pKickNode->markDirtyGeometry();
        return;
    }
    const TrackPointer trackInfo = m_waveformRenderer->getTrackInfo();
    updateKickOnsets(trackInfo ? trackInfo->getWaveform() : ConstWaveformPointer(),
            trackInfo ? trackInfo->getSampleRate() : mixxx::audio::SampleRate());

    const auto first = std::lower_bound(m_kickFrames.begin(), m_kickFrames.end(), startPosition.value());
    const auto last = std::upper_bound(first, m_kickFrames.end(), endPosition.value());
    const int count = static_cast<int>(last - first);

    const int numVerticesPerRect = 6;
    m_pKickNode->geometry().allocate(count * 2 * numVerticesPerRect);
    VertexUpdater kickUpdater{m_pKickNode->geometry().vertexDataAs<Geometry::Point2D>()};
    for (auto it = first; it != last; ++it) {
        double x = m_waveformRenderer->transformSamplePositionInRendererWorld(
                *it * 2.0, // frames -> engine samples
                positionType);
        x = qRound(x * devicePixelRatio) / devicePixelRatio;
        const float xf = static_cast<float>(x);
        // A small "T": a stem and a cap at the top of the waveform
        kickUpdater.addRectangle({xf - kKickStemWidth / 2.f, 0.f},
                {xf + kKickStemWidth / 2.f, kKickStemHeight});
        kickUpdater.addRectangle({xf - kKickCapWidth / 2.f, 0.f},
                {xf + kKickCapWidth / 2.f, kKickCapHeight});
    }
    m_pKickNode->markDirtyGeometry();
    m_pKickNode->material().setUniform(1, kKickColor);
    m_pKickNode->markDirtyMaterial();
}

} // namespace allshader
